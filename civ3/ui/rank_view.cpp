// The Historical Ranking (civ3/include/civ3/ui/end_screens.h).
//
// The screen player's rank is its score's bulbs, floor(score * 0.004),
// held to 13 (and in the result's phase to 0 and up): bulb n lights the
// title labels::rank_titles + 4n ("the Worthless" up). The draws keep the
// original's x87 sequence: floats multiplied as fild and fmul do, floor
// (0x0064bf08) as the host's with the condition codes of its own compare
// of the result with its argument, which its callers' later compares
// overwrite or leave, and _ftol.

#include "platform/timer.h"
#include "platform/window.h"
#include "civ3/crt/format.h"
#include "civ3/crt/runtime.h"
#include "civ3/engine/audio.h"
#include "civ3/engine/drawing.h"
#include "civ3/engine/pcx.h"
#include "civ3/game/labels.h"
#include "civ3/game/paths.h"
#include "civ3/game/player.h"
#include "civ3/game/scenario.h"
#include "civ3/override.h"
#include "civ3/ui/end_screens.h"

#include <cmath>
#include <cstring>
#include <optional>

CIV3_HAND_WRITTEN(surface_construct);
CIV3_HAND_WRITTEN(surface_destruct);
CIV3_HAND_WRITTEN(surface_init);
CIV3_HAND_WRITTEN(surface_release);
CIV3_HAND_WRITTEN(pcx_read);
CIV3_HAND_WRITTEN(sprite_copy_surface);
CIV3_HAND_WRITTEN(sprite_release);
CIV3_HAND_WRITTEN(sprite_draw);
CIV3_HAND_WRITTEN(sprite_draw_tinted);
CIV3_HAND_WRITTEN(window_set_rect);
CIV3_HAND_WRITTEN(window_show);
CIV3_HAND_WRITTEN(form_reset);
CIV3_HAND_WRITTEN(form_destruct);
CIV3_HAND_WRITTEN(flc_open);
CIV3_HAND_WRITTEN(flc_close);
CIV3_HAND_WRITTEN(flc_player_attach);
CIV3_HAND_WRITTEN(flc_player_decode);
CIV3_HAND_WRITTEN(flc_player_release);
CIV3_HAND_WRITTEN(pump_keyboard);
CIV3_HAND_WRITTEN(pump_mouse);
CIV3_HAND_WRITTEN(font_get);
CIV3_HAND_WRITTEN(surface_set_font);
CIV3_HAND_WRITTEN(surface_draw_text_fit);
CIV3_HAND_WRITTEN(surface_draw_text_centered);
CIV3_HAND_WRITTEN(surface_draw_text_centered_at_with_font);
CIV3_HAND_WRITTEN(text_buffer_check_ptr);
CIV3_HAND_WRITTEN(sound_set_pitch);
CIV3_HAND_WRITTEN(play_sound_effect);
CIV3_HAND_WRITTEN(feedback_on);
CIV3_HAND_WRITTEN(feedback_play);

namespace civ3::ui {

namespace {

using rc::Cpu;

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

// The art's names, in the order of their table (rank_view_art): the
// background, the banner, the 14 bulbs and the four FLCs.
constexpr uint32_t background_art = 0, banner_art = 1, bulb_art = 2, flc_art = 16;
// The jgl surface's height and width (slots 0xdc and 0xd8).
constexpr uint32_t height_slot = 0xdc, width_slot = 0xd8;
// The banner's two pictures: 0x124 by 0x22, from (1, 1) and (1, 0x25) of
// its file.
constexpr int32_t banner_width = 0x124, banner_height = 0x22, banner_step = 0x24;
// Where the bulbs, the banner's column, the warrior and the close box are
// on the screen, the label's line, and the column the leader's titles are
// centred in.
constexpr int32_t bulbs_x = 0x64, column_x = 0x34, column_width = 0xfb, heading_y = 0x94, banner_floor = 0x295;
constexpr int32_t warrior_x = 0x244, warrior_y = 0x1c7, close_x = 0x3b8, close_y = 0x2ce, title_x = 0x200, title_y = 0x24;
// The fonts: the title's, the heading's and the leader's titles'.
constexpr uint32_t title_font = 0x18, heading_font = 0x10, rank_font = 0xc;
// The interface's sound that each bulb plays, pitched by the bulb, and the
// strike's, the scratch's, the cheer's and the fall's.
constexpr uint32_t bulb_sound = 0x29, smash_sound = 0x2c, scratch_sound = 0x2b, victory_sound = 0x2d, death_sound = 0x2e;
// The phases' lengths in ms: the wait's cycle of the bulbs, its end; the
// strike's start and its length, over which its FLC plays; the result's
// blink.
constexpr int32_t wait_cycle = 0x600, wait_end = 0xc00, smash_start = 200, smash_length = 0x4b0, blink_cycle = 0x400,
                  blink_on = 0x200, blink_fade = 0x100;
// The bulbs a score lights at most, and those below which the warrior
// falls and below which it scratches its head.
constexpr double most_lit = 13.0;
constexpr int32_t falls_below = 5, cheers_from = 9;

// The original's float constants: the bulbs a point of score is worth,
// the wait's bulbs a ms, the pitch's cents a bulb (1/13 and 1/14), the
// half tint, the result's fade a ms (1/256).
constexpr float bulbs_a_point = 0x1.0624dep-8f, wait_bulbs_a_ms = 0x1.155556p-6f, thirteenth = 0x1.3b13b2p-4f,
                fourteenth = 0x1.24924ap-4f, half_tint = 0.5f, fade_a_ms = 0x1p-8f;
constexpr double quarter_turn = 0x1.921fb54411744p+0, half = 0.5, one = 1.0;

Surface surface_of(RankView self) { return {self.mem, self.addr + RankView::surface_at}; }
// What the draws pass as the surface: the form's, where `this` is one.
uint32_t surface_or_null(RankView self) { return self.addr ? self.addr + RankView::surface_at : 0; }
uint32_t art_name(Cpu& c, uint32_t k) { return rc::rd32(c.mem, globals::rank_view_art + 4 * k); }
uint32_t label(Cpu& c, uint32_t at) { return rc::rd32(c.mem, rc::rd32(c.mem, globals::text_labels) + at); }
uint32_t label_text(Cpu& c, uint32_t at) {
	return call_method(c, civ3_text_buffer_check_ptr, globals::text_buffer, {label(c, at)});
}
uint32_t frames_of(const Flc& flc) { return flc.data() ? flc.header()->frames_per_direction() : 0u; }

// floor (0x0064bf08) as its caller sees it: its result, and the condition
// codes of its compare of the result with its argument (0x0064bf99).
double floor_x87(Cpu& c, double x) {
	const double r = std::floor(x);
	rc::fcom(c, r, x);
	return r;
}
int32_t ftol(Cpu& c, double v) {
	rc::fpush(c, v);
	return static_cast<int32_t>(direct<crt::_ftol>(c));
}
// fild of a dword times a float constant.
double times(Cpu& c, int32_t n, float k) { return rc::fop(c, static_cast<double>(n), static_cast<double>(k), '*'); }
// The screen player's score's bulbs, before floor.
double score_bulbs(Cpu& c) {
	const Player p = player(c, u32(Field<int32_t>(c.mem, globals::screen_player)));
	return rc::fop(c, rc::ldf32(c.mem, p.score().addr), static_cast<double>(bulbs_a_point), '*');
}
// Its bulbs held to most_lit: floor again where they are fewer, as the
// original calls it twice.
double bulbs_held(Cpu& c) {
	const double f = floor_x87(c, score_bulbs(c));
	rc::fcom(c, f, most_lit);
	return f < most_lit ? floor_x87(c, score_bulbs(c)) : most_lit;
}

uint32_t divide(Cpu& c, uint32_t a, uint32_t b, const char* fn) {
	if (!b) divide_error(c, fn);
	return a / b;
}

// A bulb's sound, pitched by its count of cents.
void sound_bulb(Cpu& c, int32_t pitch_n, float per) {
	const int32_t pitch = ftol(c, times(c, pitch_n, per));
	call_method(c, civ3_sound_set_pitch, globals::interface_sounds + bulb_sound * uint32_t{sizeof(SoundProxyLayout)}, {u32(pitch)});
	call(c, civ3_play_sound_effect, {bulb_sound});
}

// The label beside bulb row `row`: "<the leader's name> <its title>",
// centred in the column.
void draw_title(Cpu& c, RankView self, uint32_t title_at, int32_t y) {
	rc::wr8(c.mem, globals::temp_str, 0);
	const uint32_t title = label_text(c, title_at);
	const Player p = player(c, u32(Field<int32_t>(c.mem, globals::screen_player)));
	const uint32_t name = direct<players::leader_name>(c, p).addr;
	crt::format(c, globals::temp_str, globals::str_two_texts, crt::string_arg(c, name), crt::string_arg(c, title));
	const uint32_t n = u32(static_cast<int32_t>(std::strlen(ptr(c, globals::temp_str))));
	call_method(c, civ3_surface_draw_text_centered, surface_of(self).addr, {globals::temp_str, u32(column_x), u32(y), u32(column_width), n});
}

void draw_at(Cpu& c, uint32_t sprite, uint32_t surface, int32_t x, int32_t y) {
	call_method(c, civ3_sprite_draw, sprite, {surface, u32(x), u32(y), 0});
}
void draw_tinted(Cpu& c, uint32_t sprite, uint32_t surface, int32_t x, int32_t y, float tint) {
	call_method(c, civ3_sprite_draw_tinted, sprite, {surface, u32(x), u32(y), std::bit_cast<uint32_t>(tint), 0, 0});
}
// The warrior's frame of FLC player `k`, decoded and drawn.
void draw_warrior(Cpu& c, RankView self, uint32_t k, int32_t frame) {
	const uint32_t sprite = call_method(c, civ3_flc_player_decode, self.players()[k].addr, {0, u32(frame), 0});
	draw_at(c, sprite, surface_of(self).addr, warrior_x, warrior_y);
}

// What the three phases share: the heading's font and line, whose bottom
// the bulbs' rows are counted from; the rows' font; the banner's column.
struct Rows {
	int32_t top;     // the heading's bottom, surface_draw_text_fit's
	int32_t height;  // a row's: the banner's
	int32_t text_dy; // the title's line in its row
	int32_t banner_x;
};
Rows lay_out(Cpu& c, RankView self) {
	const uint32_t s = surface_of(self).addr;
	Rows r{};
	r.top = static_cast<int32_t>(call_method(c, civ3_surface_draw_text_fit, s,
	                                         {label_text(c, labels::rank_view_heading), u32(column_x), u32(heading_y), u32(column_width)}));
	r.height = self.banners()[0].height();
	const DrawingFont font(c, call(c, civ3_font_get, {rank_font, 0, 0}));
	r.text_dy = (r.height - font.baseline_height()) / 2;
	return r;
}
int32_t banner_x(RankView self) { return (column_width - self.banners()[0].width()) / 2 + column_x; }
void set_font(Cpu& c, RankView self, uint32_t size) {
	call_method(c, civ3_surface_set_font, surface_of(self).addr, {call(c, civ3_font_get, {size, 0, 0}), 0, 0, 0});
}

// The draw's still at the reading `reading` (platform::window::Still), by the
// ms since the phase began (rank_view_draw, 0x005897d4): only in the result's
// phase (0x005897d6), and there once the warrior's frames are over
// (rank_view_draw_result, 0x0058a552, signed), within the blink's cycle
// (0x0058a35b) its steady parts: the bulb off from the end of its fade
// (0x0058a450) until it lights (0x0058a386, whose bulb's sound plays in the
// round that draws it), and on until the cycle's end. None in the other
// phases, whose bulbs and strike change with the time, and in the fade.
std::optional<uint32_t> blink_still(RankView self, uint32_t reading) {
	if (self.phase() != 2) return std::nullopt;
	const int32_t elapsed = static_cast<int32_t>(reading - self.phase_started());
	if (elapsed < smash_length) return std::nullopt;
	const int32_t blink = elapsed % blink_cycle;
	if (blink < blink_fade) return std::nullopt;
	return reading + u32((blink <= blink_on ? blink_on + 1 : blink_cycle) - blink);
}

} // namespace

void rank_view_set_up(rc::Cpu& c, RankView self) {
	constexpr uint32_t depth = 0x2d4;
	const uint32_t entry = c.esp;
	const Surface surface(c, entry - 0x2c4);
	const uint32_t rect = entry - 0x2d4;
	method_at(c, depth, civ3_surface_construct, surface.addr);
	const int32_t sw = Field<int32_t>(c.mem, globals::screen_width), sh = Field<int32_t>(c.mem, globals::screen_height);
	method_at(c, depth, civ3_surface_init, surface.addr, {u32(sw), u32(sh), 0, 1, 0, 0});
	const auto read = [&](uint32_t name) {
		const uint32_t path = direct_at<paths::scenario_resolve>(c, depth, the_scenario(c), gaddr<const char>(name), true).addr;
		method_at(c, depth, civ3_pcx_read, surface.addr, {path, 0, 0, 0x100, 1});
	};
	// The read picture's size, its height asked first.
	const auto size = [&](uint32_t& w, uint32_t& h) {
		w = h = 0;
		if (!surface.jgl_surface()) return;
		h = virtual_at(c, depth, surface.jgl_surface(), height_slot);
		if (surface.jgl_surface()) w = virtual_at(c, depth, surface.jgl_surface(), width_slot);
	};
	const auto copy = [&](Sprite sprite, uint32_t x, uint32_t y, uint32_t w, uint32_t h) {
		method_at(c, depth, civ3_sprite_copy_surface, sprite.addr, {surface.addr, x, y, w, h, 1, 1});
	};
	uint32_t w, h;
	read(art_name(c, background_art));
	size(w, h);
	copy(self.background(), 0, 0, w, h);
	const int32_t left = (sw - self.background().width()) / 2, top = (sh - self.background().height()) / 2;
	size(w, h);
	const int32_t box[] = {left, top, left + static_cast<int32_t>(w), top + static_cast<int32_t>(h)};
	for (uint32_t k = 0; k < 4; ++k) rc::wr32(c.mem, rect + 4 * k, u32(box[k]));
	if (method_at(c, depth, civ3_window_set_rect, self.addr, {rect, 0, 0, 0, 0, 0}) == 0) {
		read(art_name(c, banner_art));
		for (int32_t k = 0, y = 1; y < 1 + 2 * banner_step; ++k, y += banner_step)
			copy(self.banners()[u32(k)], 1, u32(y), banner_width, banner_height);
		for (uint32_t k = 0; k < RankView::bulb_count; ++k) {
			read(art_name(c, bulb_art + k));
			size(w, h);
			copy(self.bulbs()[k], 0, 0, w, h);
		}
		method_at(c, depth, civ3_surface_release, surface.addr);
		for (uint32_t k = 0; k < 4; ++k) {
			const Flc flc = self.flcs()[k];
			const uint32_t path =
			    direct_at<paths::scenario_resolve>(c, depth, the_scenario(c), gaddr<const char>(art_name(c, flc_art + k)), true).addr;
			method_at(c, depth, civ3_flc_open, flc.addr, {path, flc.load_flags(), 0, 1});
			method_at(c, depth, civ3_flc_player_attach, self.players()[k].addr, {flc.addr, 0});
		}
		self.closed() = 0;
		self.phase_done() = 0;
	}
	method_at(c, depth, civ3_surface_destruct, surface.addr);
}

void rank_view_show(rc::Cpu& c, RankView self) {
	direct<rank_view_set_up>(c, self);
	call(c, civ3_window_show, {self.addr});
	self.bulb_sounded() = -1;
	self.phase() = 0;
	self.phase_started() = platform_at<platform::timer::milliseconds>(c, 0);
	self.victory_sounded() = 0;
	self.smash_sounded() = 0;
	self.result_sounded() = 0;
	direct<window_open>(c, Window(c, self.addr), 0u);
	// Each phase until its draw or the input ends it, all until Escape
	// does.
	if (!self.closed()) {
		while (self.phase() < 3) {
			self.phase_done() = 0;
			self.phase_started() = platform_at<platform::timer::milliseconds>(c, 0);
			while (!self.phase_done() && !self.closed()) {
				call_virtual(c, self.addr, Window::refresh);
				call_virtual(c, self.addr, Window::present);
				call(c, civ3_pump_mouse);
				call(c, civ3_pump_keyboard);
				// The only change from the original, which goes round again at
				// once here (0x005896b1): the round waited out where it repeats.
				platform_at<platform::window::frame_wait>(c, 0, rounds::Proven::rank_view_show_round, [self](uint32_t t) { return blink_still(self, t); });
			}
			self.phase() += 1;
			if (self.closed()) break;
		}
	}
	call(c, civ3_window_show, {globals::main_screen});
	call_method(c, civ3_sprite_release, self.background().addr);
	for (uint32_t k = 0; k < 2; ++k) call_method(c, civ3_sprite_release, self.banners()[k].addr);
	for (uint32_t k = 0; k < RankView::bulb_count; ++k) call_method(c, civ3_sprite_release, self.bulbs()[k].addr);
	for (uint32_t k = 0; k < 4; ++k) {
		call_method(c, civ3_flc_close, self.flcs()[k].addr);
		call_method(c, civ3_flc_player_release, self.players()[k].addr);
	}
	call_method(c, civ3_form_reset, self.addr);
}

void rank_view_draw(rc::Cpu& c, RankView self) {
	const uint32_t s = surface_of(self).addr;
	draw_at(c, self.background().addr, surface_or_null(self), 0, 0);
	const uint32_t title = label_text(c, labels::rank_view_title);
	const uint32_t font = call(c, civ3_font_get, {title_font, 0, 0});
	if (title) {
		const uint32_t n = u32(static_cast<int32_t>(std::strlen(ptr(c, title))));
		call_method(c, civ3_surface_draw_text_centered_at_with_font, s, {font, title, u32(title_x), u32(title_y), n});
	}
	const int32_t elapsed = static_cast<int32_t>(platform_at<platform::timer::milliseconds>(c, 0) - self.phase_started());
	switch (self.phase()) {
	case 0: direct<rank_view_draw_wait>(c, self, elapsed); break;
	case 1: direct<rank_view_draw_smash>(c, self, elapsed); break;
	case 2: direct<rank_view_draw_result>(c, self, elapsed); break;
	default: break;
	}
	draw_at(c, globals::exit_box_sprite, s, close_x, close_y);
	const uint32_t box = globals::close_button_sprites + (self.hovered() == RankView::close_box ? Sprite::size : 0u);
	draw_at(c, box, s, close_x + 0x1d, close_y + 0xf);
}

void rank_view_draw_wait(rc::Cpu& c, RankView self, int32_t elapsed) {
	// The bulb the cycle is at: up the first half, down the second.
	const int32_t k = ftol(c, floor_x87(c, times(c, elapsed % wait_cycle, wait_bulbs_a_ms)));
	set_font(c, self, heading_font);
	const uint32_t s = surface_of(self).addr;
	call_method(c, civ3_surface_draw_text_fit, s, {label_text(c, labels::rank_view_heading), u32(column_x), u32(heading_y), u32(column_width)});
	const uint32_t drawn_on = surface_or_null(self);
	if (k < RankView::bulb_count - 1) {
		draw_tinted(c, self.bulbs()[u32(k)].addr, drawn_on, bulbs_x, 0, half_tint);
		draw_at(c, self.bulbs()[u32(k + 1)].addr, drawn_on, bulbs_x, 0);
		if (k + 1 != self.bulb_sounded()) {
			sound_bulb(c, (k + 1) * 1200, thirteenth);
			self.bulb_sounded() = k + 1;
		}
	} else {
		const int32_t down = 2 * (RankView::bulb_count - 1) - 1 - k;
		draw_tinted(c, self.bulbs()[u32(down + 1)].addr, drawn_on, bulbs_x, 0, half_tint);
		draw_at(c, self.bulbs()[u32(down)].addr, drawn_on, bulbs_x, 0);
		// Kept negative (-1 less the bulb) while the cycle comes down.
		if (down != -1 - self.bulb_sounded()) {
			sound_bulb(c, down * 1000, fourteenth);
			self.bulb_sounded() = -1 - down;
		}
	}
	draw_at(c, self.banners()[0].addr, s, banner_x(self), banner_floor - self.banners()[0].height());
	draw_warrior(c, self, RankView::smash, 0);
	if (elapsed > wait_end) self.phase_done() = 1;
}

void rank_view_draw_smash(rc::Cpu& c, RankView self, int32_t elapsed) {
	const int32_t lit = ftol(c, bulbs_held(c));
	// The ms that each of the strike's frames shows.
	const uint32_t frame_ms = divide(c, smash_length, frames_of(self.flcs()[RankView::smash]) - 1, "rank_view_draw_smash");
	set_font(c, self, heading_font);
	const Rows r = lay_out(c, self);
	const int32_t floor_y = banner_floor - r.height;
	const int32_t raised_y = (RankView::bulb_count - lit) * r.height + r.top;
	const int32_t bx = banner_x(self);
	int32_t frame = 0;
	set_font(c, self, rank_font);
	const uint32_t s = surface_of(self).addr;
	const auto titles = [&](int32_t count) {
		int32_t row = RankView::bulb_count;
		for (int32_t k = 0; k < count; ++k, --row) {
			draw_at(c, self.bulbs()[u32(k)].addr, s, bulbs_x, 0);
			draw_title(c, self, labels::rank_titles + 4 * u32(k), self.banners()[0].height() * row + r.text_dy + r.top);
		}
	};
	if (elapsed < smash_start) {
		self.bulb_sounded() = -1;
		draw_at(c, self.banners()[0].addr, s, bx, floor_y);
	} else if (elapsed - smash_start < smash_length) {
		const int32_t since = elapsed - smash_start;
		if (!frame_ms) divide_error(c, "rank_view_draw_smash");
		frame = since / static_cast<int32_t>(frame_ms);
		// The light's rise once the strike's 13th frame is on: a quarter of
		// a sine over the frames left.
		const int32_t rise_start = static_cast<int32_t>(frame_ms * 13u);
		const double angle = rc::fop(c, rc::fop(c, static_cast<double>(since - rise_start), quarter_turn, '*'),
		                             static_cast<double>(smash_length - rise_start), '/');
		rc::fpush(c, angle);
		rc::fsin(c);
		double rise = FST(0);
		rc::fpop(c);
		int32_t at;
		if (frame < 13) {
			rise = 0.0;
			at = ftol(c, -1.0);
		} else {
			at = ftol(c, floor_x87(c, rc::fop(c, rc::fop(c, static_cast<double>(lit), rise, '*'), half, '+')));
		}
		if (at > 0) titles(at);
		if (at != -1) {
			if (at != self.bulb_sounded()) {
				sound_bulb(c, at * 1000, fourteenth);
				self.bulb_sounded() = at;
			}
			draw_at(c, self.bulbs()[u32(at)].addr, s, bulbs_x, 0);
		}
		int32_t y;
		if (frame < 13) {
			y = ftol(c, static_cast<double>(floor_y));
		} else {
			const double up = rc::fop(c, rc::fop(c, static_cast<double>(raised_y - floor_y), rise, '*'), static_cast<double>(floor_y), '+');
			y = ftol(c, rc::fop(c, floor_x87(c, up), one, '-'));
		}
		draw_at(c, self.banners()[1].addr, s, bx, y);
		if (y == raised_y) draw_title(c, self, labels::rank_titles + 4 * u32(at), r.text_dy + y);
	} else {
		frame = static_cast<int32_t>(frames_of(self.flcs()[RankView::smash])) - 1;
		draw_at(c, self.banners()[1].addr, s, bx, raised_y);
		if (lit >= 0) titles(lit + 1);
		if (lit != self.bulb_sounded()) {
			sound_bulb(c, lit * 1000, fourteenth);
			self.bulb_sounded() = lit;
		}
		self.phase_done() = 1;
	}
	draw_warrior(c, self, RankView::smash, frame);
	if (!self.smash_sounded()) {
		self.smash_sounded() = 1;
		call(c, civ3_play_sound_effect, {smash_sound});
	}
}

void rank_view_draw_result(rc::Cpu& c, RankView self, int32_t elapsed) {
	set_font(c, self, heading_font);
	// The bulbs, from none to most_lit, floor called as often as the
	// original does: none where fewer than most_lit are none or fewer.
	bool none = false;
	const double f = floor_x87(c, score_bulbs(c));
	rc::fcom(c, f, most_lit);
	if (f < most_lit) {
		const double g = floor_x87(c, score_bulbs(c));
		rc::fcom(c, g, 0.0);
		none = !(g > 0.0);
	}
	const int32_t lit = ftol(c, none ? 0.0 : bulbs_held(c));
	const Rows r = lay_out(c, self);
	set_font(c, self, rank_font);
	const uint32_t s = surface_of(self).addr;
	for (int32_t k = 0, row = RankView::bulb_count; k < lit; ++k, --row) {
		draw_title(c, self, labels::rank_titles + 4 * u32(k), self.banners()[0].height() * row + r.text_dy + r.top);
		draw_at(c, self.bulbs()[u32(k)].addr, s, bulbs_x, 0);
	}
	const int32_t blink = elapsed % blink_cycle;
	const int32_t bx = banner_x(self);
	const int32_t row = RankView::bulb_count - lit;
	if (blink > blink_on) {
		if (lit != self.bulb_sounded()) {
			sound_bulb(c, lit * 1000, fourteenth);
			self.bulb_sounded() = lit;
		}
		draw_at(c, self.bulbs()[u32(lit)].addr, s, bulbs_x, 0);
		draw_at(c, self.banners()[1].addr, s, bx, self.banners()[0].height() * row + r.top);
	} else {
		self.bulb_sounded() = -1;
		draw_at(c, self.banners()[0].addr, s, bx, self.banners()[0].height() * row + r.top);
		if (blink < blink_fade) {
			const float tint = static_cast<float>(rc::fop(c, one, times(c, blink, fade_a_ms), '-'));
			draw_tinted(c, self.bulbs()[u32(lit)].addr, s, bulbs_x, 0, tint);
			draw_tinted(c, self.banners()[1].addr, s, bx, self.banners()[0].height() * row + r.top, tint);
		}
	}
	draw_title(c, self, labels::rank_titles + 4 * u32(lit), self.banners()[0].height() * row + r.text_dy + r.top);
	// The warrior's FLC by the rank: its last frame once the strike's time
	// is over, -1 where it has none. The fall's frames are counted with the
	// scratch's (0x0058a578).
	const auto frame_of = [&](uint32_t shown, uint32_t counted) {
		if (elapsed >= smash_length) {
			const Flc flc = self.flcs()[shown];
			return flc.data() ? static_cast<int32_t>(frames_of(flc)) - 1 : -1;
		}
		const uint32_t frame_ms = divide(c, smash_length, frames_of(self.flcs()[counted]), "rank_view_draw_result");
		return static_cast<int32_t>(divide(c, u32(elapsed), frame_ms, "rank_view_draw_result"));
	};
	if (lit < falls_below) {
		draw_warrior(c, self, RankView::death, frame_of(RankView::death, RankView::scratch));
		if (!self.result_sounded()) {
			self.result_sounded() = 1;
			call(c, civ3_play_sound_effect, {death_sound});
		}
	} else if (lit >= cheers_from) {
		draw_warrior(c, self, RankView::victory, frame_of(RankView::victory, RankView::victory));
		if (!self.victory_sounded()) {
			self.victory_sounded() = 1;
			call(c, civ3_play_sound_effect, {victory_sound});
		}
	} else {
		draw_warrior(c, self, RankView::scratch, frame_of(RankView::scratch, RankView::scratch));
		if (!self.result_sounded()) {
			self.result_sounded() = 1;
			call(c, civ3_play_sound_effect, {scratch_sound});
		}
	}
}

namespace {

bool in_close_box(rc::Cpu& c, int32_t x, int32_t y) {
	const Sprite box(c, globals::exit_box_sprite);
	return x >= close_x && x < box.width() + close_x && y >= close_y && y < box.height() + close_y;
}

} // namespace

void rank_view_mouse_move(rc::Cpu& c, RankView self, int32_t x, int32_t y) {
	if (!in_close_box(c, x, y)) {
		self.hovered() = -1;
		return;
	}
	if (self.hovered() != RankView::close_box && call(c, civ3_feedback_on))
		call(c, civ3_feedback_play, {globals::str_mouseoverleft});
	self.hovered() = RankView::close_box;
}

void rank_view_click(rc::Cpu& c, RankView self, int32_t x, int32_t y) {
	self.hovered() = in_close_box(c, x, y) ? RankView::close_box : -1;
	self.phase_done() = self.hovered() == RankView::close_box;
}

uint32_t rank_view_key_down(rc::Cpu&, RankView self, uint32_t, uint32_t key) {
	if (key == 0xd) {
		self.phase_done() = 1;
		return 1;
	}
	if (key == 0x1b) {
		self.closed() = 1;
		self.phase_done() = 1;
		return 1;
	}
	return 0;
}

void rank_view_destruct(rc::Cpu& c, RankView self) {
	direct<crt::eh_vector_destructor_iterator>(c, gaddr<void>(self.players()[0].addr), uint32_t{sizeof(FlcPlayerLayout)}, 4,
	                                          entries::flc_player_destruct);
	direct<crt::eh_vector_destructor_iterator>(c, gaddr<void>(self.flcs()[0].addr), uint32_t{sizeof(FlcLayout)}, 4, entries::flc_destruct);
	direct<crt::eh_vector_destructor_iterator>(c, gaddr<void>(self.bulbs()[0].addr), Sprite::size, RankView::bulb_count,
	                                          entries::sprite_destruct);
	direct<crt::eh_vector_destructor_iterator>(c, gaddr<void>(self.banners()[0].addr), Sprite::size, 2, entries::sprite_destruct);
	self.background().vtable() = globals::sprite_vtable;
	call_method(c, civ3_sprite_release, self.background().addr);
	call_method(c, civ3_form_destruct, self.addr);
}

} // namespace civ3::ui

CIV3_ADAPTER(rank_view_set_up, civ3::ui::rank_view_set_up);
CIV3_ADAPTER(rank_view_show, civ3::ui::rank_view_show);
CIV3_ADAPTER(rank_view_draw, civ3::ui::rank_view_draw);
CIV3_ADAPTER(rank_view_draw_wait, civ3::ui::rank_view_draw_wait);
CIV3_ADAPTER(rank_view_draw_smash, civ3::ui::rank_view_draw_smash);
CIV3_ADAPTER(rank_view_draw_result, civ3::ui::rank_view_draw_result);
CIV3_ADAPTER(rank_view_mouse_move, civ3::ui::rank_view_mouse_move);
CIV3_ADAPTER(rank_view_click, civ3::ui::rank_view_click);
CIV3_ADAPTER(rank_view_key_down, civ3::ui::rank_view_key_down);
CIV3_ADAPTER(rank_view_destruct, civ3::ui::rank_view_destruct);

CIV3_HAND_WRITTEN(operator_delete);

// Its deleting destructor, slot 0 of its vtable, and the same from its
// surface part's (slot 0xc), which `this` 0x274 into it is.
CIV3_THISCALL(rank_view_delete, 1) {
	const uint32_t self = c.ecx;
	civ3::direct<civ3::ui::rank_view_destruct>(c, civ3::RankView(c, self));
	if (A(0) & 1) civ3::direct<civ3::crt::operator_delete>(c, civ3::gaddr<void>(self));
	return self;
}
CIV3_THISCALL(rank_view_part_delete, 1) {
	return civ3::call_method(c, civ3_rank_view_delete, c.ecx - civ3::RankView::surface_at, {A(0)});
}
