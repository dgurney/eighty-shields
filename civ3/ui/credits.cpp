// The credits' screen (civ3/include/civ3/ui/credits.h): its loaded parts
// let go of, its frames, its input and its end.

#include "civ3/override.h"
#include "civ3/ui/credits.h"

#include "platform/input.h"
#include "platform/timer.h"
#include "civ3/crt/runtime.h"
#include "civ3/engine/drawing.h"
#include "civ3/game/labels.h"
#include "civ3/game/paths.h"
#include "civ3/game/scenario.h"
#include "civ3/ui/game_popup.h"

#include <cstring>

CIV3_HAND_WRITTEN(free);
CIV3_HAND_WRITTEN(malloc);
CIV3_HAND_WRITTEN(operator_delete);
CIV3_HAND_WRITTEN(sprite_construct);
CIV3_HAND_WRITTEN(sprite_copy_surface);
CIV3_HAND_WRITTEN(sprite_release);
CIV3_HAND_WRITTEN(credits_entry_destruct);
CIV3_HAND_WRITTEN(font_get);
CIV3_HAND_WRITTEN(font_text_width);
CIV3_HAND_WRITTEN(surface_construct);
CIV3_HAND_WRITTEN(surface_release);
CIV3_HAND_WRITTEN(surface_set_font);
CIV3_HAND_WRITTEN(surface_set_style0);
CIV3_HAND_WRITTEN(surface_set_clip);
CIV3_HAND_WRITTEN(surface_line_height);
CIV3_HAND_WRITTEN(surface_draw_text_centered);
CIV3_HAND_WRITTEN(surface_draw_text_centered_at_with_font);
CIV3_HAND_WRITTEN(pcx_read);
CIV3_HAND_WRITTEN(sprite_draw);
CIV3_HAND_WRITTEN(sprite_draw_direct);
CIV3_HAND_WRITTEN(sprite_draw_tinted);
CIV3_HAND_WRITTEN(window_create);
CIV3_HAND_WRITTEN(window_shown);
CIV3_HAND_WRITTEN(form_clear);
CIV3_HAND_WRITTEN(form_reset);
CIV3_HAND_WRITTEN(form_destruct);
CIV3_HAND_WRITTEN(timer_destruct);
CIV3_HAND_WRITTEN(surface_destruct);
CIV3_HAND_WRITTEN(credits_destruct);
CIV3_HAND_WRITTEN(credits_delete);
CIV3_HAND_WRITTEN(window_show);
CIV3_HAND_WRITTEN(play_sound_effect);
CIV3_HAND_WRITTEN(window_open);
CIV3_HAND_WRITTEN(pump_mouse);
CIV3_HAND_WRITTEN(pump_keyboard);
CIV3_HAND_WRITTEN(flush_paint_messages);
CIV3_HAND_WRITTEN(text_buffer_check_ptr);
CIV3_HAND_WRITTEN(text_open);
CIV3_HAND_WRITTEN(text_read_line);
CIV3_HAND_WRITTEN(text_close);

namespace civ3::ui {

namespace {

constexpr uint32_t entry_next = 0xac, entry_sprite = 0x80;
constexpr int32_t first_scrolled = 0x54;

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

// The stages (Credits::stage).
enum Stage : int32_t {
	pictures = 1,
	scroll_start = 2,
	scroll = 3,
	background_fade = 4,
};
// The screen's size, which the scroll is laid out in.
constexpr int32_t screen_w = 0x400, screen_h = 0x300;
// The pictures' stage: its wait before the first entry, each entry's time
// and its fade's (all ms), and where each side's picture and lines are.
constexpr int32_t first_wait = 0x800, entry_time = 0x1400, fade_time = 0x800, crossfade_end = 0x1c00;
constexpr int32_t left_x = 0x8b, left_y = 0x78, right_x = 0x2a7, right_y = 0x199;
// The lines: the first at the far side's x, and its two lines' y.
constexpr int32_t text_left_x = 0x153, text_right_x = 0x2a7;
constexpr int32_t text_y = 0xb4, text_second_y = 0xe6, text_side_step = 0x121;
// The fonts: the scroll's, an entry's first line's and its second's
// (font_get's sizes).
constexpr uint32_t scroll_font = 0x18, first_font = 0x24, second_font = 0x14;
// The fade's step (ms) and its share's step; the whole share.
constexpr uint32_t step_ms = 0x50;
constexpr double fade_step = 0.0625, opaque = 1.0;
// A share of the fade by the ms (1/2048), the grey's level by them
// (255/2048), and its level by a share.
constexpr double per_ms = 0.00048828125, grey_per_ms = 0.12451171875, grey_per_share = 255.0;
// The grey's levels too dark to draw the lines in.
constexpr uint8_t darkest = 0xf;
// The scroll's clip: the screen but 0x32 at the left and 0x34 at the right.
constexpr int32_t clip_left = 0x32, clip_right = 0x3cc;
// White, and the empty grey, in RGB555 (map_view_draw.cpp's note on jgl's
// IsRGB565, which the original asks and these colours take its 0 for; the
// clear's black it pushes whatever the answer, 0x004f85b5).
constexpr uint32_t white = 0x80007fffu, black = 0x80000000u;
constexpr uint32_t none = 0xffffffffu;
// The sprites' indexes of the lines' logos (Credits::sprites).
constexpr uint32_t bink_logo = 1, mss_logo = 2;

// A grey of `level` (0 to 255) in RGB555.
uint32_t grey(uint8_t level) {
	const uint32_t v = level >> 3;
	return 0x80000000u | v << 10 | v << 5 | v;
}

// A float's bits, as the original pushes a float argument.
uint32_t float_bits(double v) {
	const float f = static_cast<float>(v);
	uint32_t bits;
	std::memcpy(&bits, &f, sizeof bits); // raw: a host float
	return bits;
}

uint32_t label_text(rc::Cpu& c, uint32_t depth, uint32_t offset) {
	return method_at(c, depth, civ3_text_buffer_check_ptr, globals::text_buffer,
	                 {rc::rd32(c.mem, rc::rd32(c.mem, globals::text_labels) + offset)});
}

} // namespace

void credits_free(rc::Cpu& c, Credits self) {
	constexpr uint32_t depth = 0x10;
	for (uint32_t k = 0; k < 0x200; ++k) {
		const uint32_t at = self.stack().addr + 4 * k;
		if (const uint32_t block = rc::rd32(c.mem, at)) {
			call_at(c, depth, civ3_free, {block});
			rc::wr32(c.mem, at, 0);
		}
	}
	for (const uint32_t k : {0u, 2u, 1u, 3u}) {
		if (const uint32_t sprite = self.sprites()[k]) {
			virtual_at(c, depth, sprite, 0, {1});
			self.sprites()[k] = 0;
		}
	}
	while (const uint32_t entry = self.entries()) {
		self.entries() = rc::rd32(c.mem, entry + entry_next);
		method_at(c, depth, civ3_credits_entry_destruct, entry);
		call_at(c, depth, civ3_operator_delete, {entry});
	}
	self.count() = 0;
	self.scrolled() = first_scrolled;
}

void credits_set_up(rc::Cpu& c, Credits self) {
	const int32_t y = static_cast<int32_t>(rc::rd32(c.mem, globals::screen_height) - u32(screen_h)) / 2;
	const int32_t x = static_cast<int32_t>(rc::rd32(c.mem, globals::screen_width) - u32(screen_w)) / 2;
	call_method(c, civ3_window_create, self.addr, {u32(x), u32(y), u32(screen_w), u32(screen_h), 0, 0, 0, 0, 0});
	self.scrolled() = first_scrolled;
	self.ticked() = 0;
	const DrawingFont font(c, call(c, civ3_font_get, {scroll_font, 0, 0}));
	self.scroll_font() = font.addr;
	const int32_t extra = font.extra_height();
	self.line_height() = extra < 0 ? font.line_height().get() : font.baseline_height() + extra;
	const Button button = self.button_59c();
	direct<button_create>(c, button, gaddr<const char>(0), 0, 0x3b8, 0x2ce, 0x48, 0x30, gaddr<void>(self.addr), 0u);
	for (uint32_t k = 0; k < 3; ++k) button.images()[k] = globals::advisor_close_sprites + Sprite::size * k;
	rc::wr8(c.mem, globals::temp_str, 0);
	copy_str(c, globals::temp_str, label_text(c, 0, labels::exit_word));
	direct<button_set_tooltip>(c, button, gaddr<const char>(globals::temp_str));
	call_virtual(c, button.addr, Window::close);
	call_method(c, civ3_surface_set_font, self.form().surface().addr, {self.scroll_font().get(), 0, 0, 0});
}

void credits_load(rc::Cpu& c, Credits self) {
	// Original frame: 12-byte SEH record, 0x2c4-byte locals (Surface at esp+0x1c = entry_esp-0x2c4),
	// and four saved registers (total depth 0x2e0).
	constexpr uint32_t depth = 0x2e0;
	const uint32_t surf = c.esp - 0x2c4;
	const auto resolve = [&](uint32_t name) {
		return direct_at<paths::scenario_resolve>(c, depth, the_scenario(c), gaddr<const char>(name), true);
	};
	const auto read_pcx = [&](uint32_t name) {
		const gaddr<char> path = resolve(name);
		method_at(c, depth, civ3_pcx_read, surf, {path.addr, 0, 0, 0x100, 1});
	};
	const auto copy_surface_sized = [&](uint32_t sprite) {
		const Surface s(c, surf);
		int32_t h = 0, w = 0;
		if (const uint32_t jgl = s.jgl_surface()) {
			h = static_cast<int32_t>(virtual_at(c, depth, jgl, jgl_surface::height));
			if (const uint32_t jgl2 = s.jgl_surface()) w = static_cast<int32_t>(virtual_at(c, depth, jgl2, jgl_surface::width));
		}
		method_at(c, depth, civ3_sprite_copy_surface, sprite, {surf, 0, 0, u32(w), u32(h), 1, 1});
	};
	const auto load_logo = [&](uint32_t index, uint32_t name) {
		read_pcx(name);
		if (self.sprites()[index]) return;
		const uint32_t mem = direct_at<crt::operator_new>(c, depth, Sprite::size).addr;
		const uint32_t sprite = mem ? method_at(c, depth, civ3_sprite_construct, mem) : 0;
		self.sprites()[index] = sprite;
		copy_surface_sized(self.sprites()[index].get());
	};

	method_at(c, depth, civ3_surface_construct, surf);
	self.count() = 0;
	self.entries() = 0;
	direct_at<credits_free>(c, depth, self);

	read_pcx(globals::str_credits_complete_back);
	method_at(c, depth, civ3_sprite_copy_surface, self.sprite_1498().addr, {surf, 0, 0, u32(screen_w), u32(screen_h), 1, 1});

	read_pcx(globals::str_credits_background);
	if (!self.sprites()[0]) {
		const uint32_t mem = direct_at<crt::operator_new>(c, depth, Sprite::size).addr;
		const uint32_t sprite = mem ? method_at(c, depth, civ3_sprite_construct, mem) : 0;
		self.sprites()[0] = sprite;
		method_at(c, depth, civ3_sprite_copy_surface, sprite, {surf, 0, 0, u32(screen_w), u32(screen_h), 1, 1});
	}

	load_logo(bink_logo, globals::str_credits_bink);
	load_logo(mss_logo, globals::str_credits_mss);

	const gaddr<char> xcredit_path = resolve(globals::str_credits_file);
	if (call_at(c, depth, civ3_text_open, {xcredit_path.addr, globals::str_credits_xcredit}) == 0) {
		uint32_t tail = 0;
		for (uint32_t line = call_at(c, depth, civ3_text_read_line); rc::rd8(c.mem, line) != 0;
		     line = call_at(c, depth, civ3_text_read_line)) {
			if (rc::rd8(c.mem, line) == '#') break;
			const int32_t len = static_cast<int32_t>(std::strlen(ptr(c, line)));
			int32_t first_sep = 0;
			while (first_sep < len && rc::rd8(c.mem, line + u32(first_sep)) != ';') ++first_sep;
			if (first_sep >= len) break;
			rc::wr8(c.mem, line + u32(first_sep), 0);
			const uint32_t first_line = line;
			const uint32_t second_line = line + u32(first_sep + 1);
			const int32_t rem = len - (first_sep + 1);
			int32_t second_sep = 0;
			while (second_sep < rem && rc::rd8(c.mem, second_line + u32(second_sep)) != ';') ++second_sep;
			if (second_sep >= rem) break;
			rc::wr8(c.mem, second_line + u32(second_sep), 0);
			const uint32_t art_name = second_line + u32(second_sep + 1);

			rc::wr8(c.mem, globals::temp_str, 0);
			copy_str(c, globals::temp_str, globals::str_credits_art_dir);
			copy_str(c, globals::temp_str + u32(std::strlen(ptr(c, globals::temp_str))), art_name);
			read_pcx(globals::temp_str);

			const uint32_t mem = direct_at<crt::operator_new>(c, depth, CreditsEntry::size).addr;
			if (mem) method_at(c, depth, civ3_sprite_construct, CreditsEntry(c, mem).sprite().addr);
			if (self.entries()) {
				CreditsEntry(c, tail).next() = mem;
			} else {
				self.entries() = mem;
			}
			tail = mem;
			const CreditsEntry entry(c, tail);
			copy_str(c, entry.first_line().addr, first_line);
			copy_str(c, entry.second_line().addr, second_line);
			copy_surface_sized(entry.sprite().addr);
			entry.next() = 0;
		}
	}

	method_at(c, depth, civ3_surface_release, surf);

	const gaddr<char> credits_path = resolve(globals::str_credits_file);
	if (call_at(c, depth, civ3_text_open, {credits_path.addr, globals::str_credits_section}) == 0) {
		self.max_line_width() = 0;
		for (uint32_t line = call_at(c, depth, civ3_text_read_line); rc::rd8(c.mem, line) != '#';
		     line = call_at(c, depth, civ3_text_read_line)) {
			const uint32_t raw = rc::rd32(c.mem, globals::prefs_value);
			const uint32_t block = call_at(c, depth, civ3_malloc, {u32(std::strlen(ptr(c, raw))) + 1});
			self.stack()[u32(self.count().get())] = static_cast<int32_t>(block);
			const uint32_t stored = static_cast<uint32_t>(self.stack()[u32(self.count().get())].get());
			if (stored) {
				self.count() = self.count() + 1;
				copy_str(c, stored, rc::rd32(c.mem, globals::prefs_value));
				// Original uses a max() macro (0x004f7d00..0x004f7d3a) that evaluates
				// font_text_width a second time when max_line_width <= width.
				const uint32_t saved = static_cast<uint32_t>(self.stack()[u32(self.count() - 1)].get());
				const int32_t cur_max = self.max_line_width();
				const int32_t w = static_cast<int32_t>(
				    method_at(c, depth, civ3_font_text_width, self.scroll_font().get(), {saved}));
				if (cur_max > w) {
					self.max_line_width() = cur_max;
				} else {
					const uint32_t saved2 = static_cast<uint32_t>(self.stack()[u32(self.count() - 1)].get());
					self.max_line_width() = static_cast<int32_t>(
					    method_at(c, depth, civ3_font_text_width, self.scroll_font().get(), {saved2}));
				}
			}
		}
		call_at(c, depth, civ3_text_close);
	}

	method_at(c, depth, civ3_surface_destruct, surf);
}

void credits_draw(rc::Cpu& c, Credits self) {
	// Its local that the original passes on: the scroll's clip.
	constexpr uint32_t depth = 0x3c;
	const uint32_t clip = c.esp - 0x10;
	const uint32_t surface = self.addr + Form::surface_at;
	const auto now = [&] { return platform_at<platform::timer::milliseconds>(c, depth); };
	const auto font = [&](uint32_t size) { return call_at(c, depth, civ3_font_get, {size, 0, 0}); };
	const auto colour = [&](uint32_t value) { method_at(c, depth, civ3_surface_set_style0, surface, {value, none, 2, 2}); };
	// A share or a level of the grey, by an int of ms as the original loads
	// it (fild) and its constant's product, as the x87 rounds it.
	const auto times = [&](int32_t ms, double by) { return rc::fop(c, static_cast<double>(ms), by, '*'); };
	const auto level = [&](double v) {
		rc::fpush(c, v);
		return static_cast<uint8_t>(direct_at<crt::_ftol>(c, depth));
	};
	const auto sprite = [&](uint32_t k) { return Sprite(c, self.sprites()[k].get()); };
	const auto centred_x = [&](const Sprite& s) { return (screen_w - s.trimmed_width()) / 2; };

	method_at(c, depth, civ3_surface_set_font, surface, {font(scroll_font), 0, 0, 0});
	colour(white);
	if (self.stage() == scroll) method_at(c, depth, civ3_sprite_draw, self.sprite_1498().addr, {surface, 0, 0, 0});
	// The first line shown and its y: those scrolled off the top gone.
	int32_t y = screen_h - self.scrolled();
	const int32_t line_height = self.line_height();
	int32_t first = 0;
	if (y <= static_cast<int32_t>(0u - u32(line_height))) {
		if (line_height == 0) divide_error(c, "credits_draw");
		first = static_cast<int32_t>(0u - u32(y / line_height));
		y %= line_height;
	}

	if (self.stage() == pictures) {
		method_at(c, depth, civ3_sprite_draw, self.sprite_1498().addr, {surface, 0, 0, 0});
		const auto end_pictures = [&] {
			self.stage() = scroll_start;
			self.started() = now();
		};
		if (now() - self.started() <= u32(first_wait)) return;
		uint32_t entry = self.entries();
		for (int32_t n = self.entry_shown(); n != 0; --n) {
			if (!entry) return end_pictures();
			entry = rc::rd32(c.mem, entry + Credits::entry_next);
		}
		if (!entry) return end_pictures();
		int32_t shown = self.entry_shown();
		int32_t t = static_cast<int32_t>(now() + (0u - u32(first_wait) - u32(shown) * u32(entry_time) - self.started()));
		if (t > crossfade_end) {
			entry = rc::rd32(c.mem, entry + Credits::entry_next);
			t -= entry_time;
			self.entry_shown() = shown + 1;
		}
		if (!entry) return end_pictures();
		const auto odd = [&] { return (self.entry_shown() & 1) != 0; };
		// An entry's two lines at its side's place (`near` for the side of
		// the entry shown, else the other).
		const auto lines = [&](uint32_t e, bool near) {
			// The lines go at the left beside a picture at the right.
			const bool left = odd() == near;
			const int32_t x = left ? text_left_x : text_right_x;
			const uint32_t first_line_font = font(first_font);
			if (e)
				method_at(c, depth, civ3_surface_draw_text_centered_at_with_font, surface,
				          {first_line_font, e, u32(x), u32(text_y + (left ? text_side_step : 0)), u32(static_cast<int32_t>(std::strlen(ptr(c, e))))});
			const bool second_left = odd() == near;
			const int32_t second_x = second_left ? text_left_x : text_right_x;
			const uint32_t second = font(second_font);
			const uint32_t line = e + Credits::entry_second_line;
			if (!line) return;
			method_at(c, depth, civ3_surface_draw_text_centered_at_with_font, surface,
			          {second, line, u32(second_x), u32(text_second_y + (second_left ? text_side_step : 0)),
			           u32(static_cast<int32_t>(std::strlen(ptr(c, line))))});
		};
		const auto side_x = [&](bool right) { return right ? right_x : left_x; };
		const auto side_y = [&](bool right) { return right ? right_y : left_y; };
		if (t < fade_time) {
			// Faded in, at the left whichever entry it is.
			method_at(c, depth, civ3_sprite_draw_tinted, entry + Credits::entry_sprite,
			          {surface, u32(left_x), u32(left_y), float_bits(times(t, per_ms)), 0, 0});
			const uint8_t g = level(times(t, grey_per_ms));
			if (g <= darkest) return;
			colour(grey(g));
			lines(entry, true);
			return;
		}
		if (t < entry_time) {
			method_at(c, depth, civ3_sprite_draw, entry + Credits::entry_sprite, {surface, u32(side_x(odd())), u32(side_y(odd())), 0});
			lines(entry, true);
			return;
		}
		// The crossfade: this one out, the next in at the other side.
		const int32_t left_ms = crossfade_end - t;
		const double out = times(left_ms, per_ms);
		method_at(c, depth, civ3_sprite_draw_tinted, entry + Credits::entry_sprite,
		          {surface, u32(side_x(odd())), u32(side_y(odd())), float_bits(out), 0, 0});
		const uint8_t g = level(times(left_ms, grey_per_ms));
		if (g > darkest) {
			colour(grey(g));
			lines(entry, true);
		}
		const uint32_t next = rc::rd32(c.mem, entry + Credits::entry_next);
		if (!next) return;
		method_at(c, depth, civ3_sprite_draw_tinted, next + Credits::entry_sprite,
		          {surface, u32(side_x(!odd())), u32(side_y(!odd())), float_bits(times(t - entry_time, per_ms)), 0, 0});
		const uint8_t g2 = level(rc::fop(c, rc::fop(c, opaque, out, '-'), grey_per_share, '*'));
		if (g2 <= darkest) return;
		colour(grey(g2));
		lines(rc::rd32(c.mem, entry + Credits::entry_next), false);
		return;
	}
	if (self.stage() == scroll_start) {
		method_at(c, depth, civ3_sprite_draw, self.sprite_1498().addr, {surface, 0, 0, 0});
		self.stage() = scroll;
		self.started() = now();
		self.scrolled() = first_scrolled;
		return;
	}
	if (first < self.count()) {
		for (const auto& [k, v] : {std::pair{0u, clip_left}, std::pair{1u, 0}, std::pair{2u, clip_right}, std::pair{3u, screen_h}})
			rc::wr32(c.mem, clip + 4 * k, u32(v));
		method_at(c, depth, civ3_surface_set_clip, surface, {clip});
		for (int32_t line = first; y < screen_h; ++line) {
			if (line >= self.count() || line < 0) break;
			const auto text = [&] { return static_cast<uint32_t>(self.stack()[u32(line)].get()); };
			const auto is = [&](const char* s) { return std::strcmp(ptr(c, text()), s) == 0; };
			if (rc::rd8(c.mem, text()) && !is("$bink") && !is("$mss") && text())
				method_at(c, depth, civ3_surface_draw_text_centered, surface,
				          {text(), 0, u32(y), u32(screen_w), u32(static_cast<int32_t>(std::strlen(ptr(c, text()))))});
			if (rc::rd8(c.mem, text()) && is("$bink"))
				method_at(c, depth, civ3_sprite_draw_direct, sprite(bink_logo).addr, {surface, u32(centred_x(sprite(bink_logo))), u32(y), 0});
			if (rc::rd8(c.mem, text()) && is("$mss"))
				method_at(c, depth, civ3_sprite_draw, sprite(mss_logo).addr, {surface, u32(centred_x(sprite(mss_logo))), u32(y), 0});
			y += self.line_height();
		}
		if (const uint32_t jgl = Surface(c, surface).jgl_surface()) virtual_at(c, depth, jgl, jgl_surface::reset_clip);
		return;
	}
	// Every line has gone up: the pointer hidden, the button closed, and the
	// background faded out. The original's stages 5 to 7 after it (the fourth
	// sprite faded in, held and faded out, 0x004f8617 to 0x004f87ec) are left
	// out, as no state reaches them: the stage is set only to 0 and 1 by
	// credits_run (0x004f8a2b, 0x004f8a55), 2 to 4 here (0x004f84bb,
	// 0x004f84f0, 0x004f8556) and 6 and 7 in those stages (0x004f86bd,
	// 0x004f86f1), never to 5; the object is the global credits, whose
	// address only 0x004f7471, 0x004f7491 and 0x0055057a take. Nor does
	// anything make the fourth sprite (0x004f755a and credits_free set it
	// to none), which they would draw.
	while (platform_at<platform::input::show_cursor>(c, depth, false) >= 0) {
	}
	if (method_at(c, depth, civ3_window_shown, self.button_59c().addr)) virtual_at(c, depth, self.button_59c().addr, Window::close);
	if (self.stage() == scroll) {
		self.stage() = background_fade;
		self.step_time() = now();
		return;
	}
	if (self.stage() != background_fade) return;
	if (now() - self.step_time() <= step_ms) return;
	// The share compared with the last step's, as the original's fcomp sets
	// the x87's condition codes.
	const double alpha = static_cast<double>(self.alpha().get());
	rc::fcom(c, alpha, fade_step);
	if (alpha == fade_step) {
		self.alpha() = 0.0f;
		self.done() = 1;
		return;
	}
	method_at(c, depth, civ3_form_clear, self.addr, {black});
	method_at(c, depth, civ3_sprite_draw_tinted, self.sprite_1498().addr,
	          {surface, 0, 0, rc::rd32(c.mem, self.alpha().addr), 0, 0});
	self.alpha() = static_cast<float>(rc::fop(c, static_cast<double>(self.alpha().get()), fade_step, '-'));
	self.step_time() = now();
}

void credits_paint(rc::Cpu& c, Credits self) {
	if (!self.stage()) return;
	const int32_t h = static_cast<int32_t>(method_at(c, 4, civ3_surface_line_height, self.addr + Form::surface_at));
	self.scrolled() = self.scrolled() + h / 8;
	// The original's tail jump, from its entry esp.
	direct<credits_draw>(c, self);
}

uint32_t credits_key(rc::Cpu&, Credits self, int32_t, int32_t key) {
	constexpr int32_t escape = 0x1b, enter = 0xd;
	if (key == escape || key == enter) self.done() = 1;
	return 1;
}

uint32_t credits_command(rc::Cpu&, Credits self, int32_t id) {
	if (id == 0) self.done() = 1;
	return u32(id);
}

void credits_run(rc::Cpu& c, Credits self) {
	// The sound of its opening and its close, and the time between ticks (ms):
	// a tick comes once more than this passed since the last.
	constexpr uint32_t whoosh = 0x15, tick_ms = 0x32;
	const auto now = [&] { return platform_at<platform::timer::milliseconds>(c, 0); };
	const auto drain = [&] {
		call(c, civ3_pump_mouse);
		call(c, civ3_pump_keyboard);
		call(c, civ3_flush_paint_messages);
	};
	direct<credits_set_up>(c, self);
	call(c, civ3_window_show, {self.addr});
	call(c, civ3_play_sound_effect, {whoosh});
	self.done() = 0;
	direct<credits_load>(c, self);
	self.stage() = 0;
	self.alpha() = 1.0f;
	direct<window_open>(c, self.form().window(), 0u);
	virtual_at(c, 0, self.button_59c().addr, Window::open, {0});
	self.stage() = pictures;
	self.entry_shown() = 0;
	drain();
	const uint32_t started = now();
	self.ticked() = started;
	self.started() = started;
	while (!self.done()) {
		// The original's own test, after every wait too.
		if (now() - self.ticked() > tick_ms) {
			self.ticked() = now();
			virtual_at(c, 0, self.addr, Window::refresh);
			drain();
		} else {
			// The only change from the original, which spins on the clock
			// here (0x004f8a96, 0x004f8ac4) until the test holds.
			platform_at<platform::timer::wait_until>(c, 0, spins::Proven::credits_run_tick, self.ticked() + tick_ms + 1);
		}
	}
	call(c, civ3_play_sound_effect, {whoosh});
	virtual_at(c, 0, self.addr, Window::close);
	method_at(c, 0, civ3_form_reset, self.addr);
	call(c, civ3_window_show, {globals::main_screen});
	while (platform_at<platform::input::show_cursor>(c, 0, true) < 0) {
	}
}

void credits_entry_destruct(rc::Cpu& c, uint32_t entry) {
	const uint32_t sprite = entry + entry_sprite;
	rc::wr32(c.mem, sprite, globals::sprite_vtable);
	method_at(c, 0, civ3_sprite_release, sprite);
}

} // namespace civ3::ui

CIV3_ADAPTER(credits_free, civ3::ui::credits_free);
CIV3_ADAPTER(credits_entry_destruct, civ3::ui::credits_entry_destruct);
CIV3_ADAPTER(credits_set_up, civ3::ui::credits_set_up);
CIV3_ADAPTER(credits_load, civ3::ui::credits_load);
CIV3_ADAPTER(credits_draw, civ3::ui::credits_draw);
CIV3_ADAPTER(credits_paint, civ3::ui::credits_paint);
CIV3_ADAPTER(credits_key, civ3::ui::credits_key);
CIV3_ADAPTER(credits_command, civ3::ui::credits_command);
CIV3_ADAPTER(credits_run, civ3::ui::credits_run);

// Its destructor (0x004f8b20): its vtables, its form reset, then its
// members' destructors, the last first, its buttons' and its sprite's
// inlined.
CIV3_THISCALL(credits_destruct, 0) {
	const civ3::Credits self(c, c.ecx);
	self.form().window().vtable() = civ3::globals::credits_vtable;
	self.form().surface().vtable() = civ3::globals::credits_part_vtable;
	civ3::call_method(c, civ3_form_reset, self.addr);
	civ3::call_method(c, civ3_timer_destruct, self.addr + offsetof(civ3::CreditsLayout, timer));
	civ3::ui::destruct_popup_button<civ3::ui::Inline::once>(c, 0, self.button_1cf4());
	civ3::call_method(c, civ3_surface_destruct, self.surface_1a3c().addr);
	civ3::call_method(c, civ3_form_destruct, self.form_14c4().addr);
	self.sprite_1498().vtable() = civ3::globals::sprite_vtable;
	civ3::call_method(c, civ3_sprite_release, self.sprite_1498().addr);
	civ3::ui::destruct_popup_button<civ3::ui::Inline::once>(c, 0, self.button_59c());
	return civ3::call_method(c, civ3_form_destruct, self.addr);
}

// Its scalar deleting destructor, slot 0 of its vtable, and the same from its
// surface's (slot 0xc), which `this` 0x274 into the form is.
CIV3_THISCALL(credits_delete, 1) {
	const uint32_t self = c.ecx;
	civ3::call_method(c, civ3_credits_destruct, self);
	if (A(0) & 1) civ3::direct<civ3::crt::operator_delete>(c, civ3::gaddr<void>(self));
	return self;
}
CIV3_THISCALL(credits_delete_from_surface, 1) {
	return civ3::call_method(c, civ3_credits_delete, c.ecx - civ3::Form::surface_at, {A(0)});
}
