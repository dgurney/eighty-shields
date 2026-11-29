#include "civ3/engine/window.h"
#include "civ3/engine/state.h"
#include "civ3/ui/credits.h"
#include "civ3/game/prefs.h"
#include "civ3/ui/front_end.h"
#include "civ3/guest/code.h"
#include "civ3/guest/frame.h"
#include "civ3/guest/bytes.h"
#include "civ3/engine/drawing.h"
#include "civ3/engine/files.h"
#include "civ3/engine/text.h"
#include "civ3/engine/sprites.h"
#include "civ3/engine/startup.h"
#include "civ3/engine/timer.h"
#include "civ3/game/audio.h"
#include "civ3/ui/controls.h"
// The credits' screen (civ3/include/civ3/ui/credits.h): its loaded parts
// let go of, its frames, its input and its end.

#include "civ3/engine/flc.h"
#include "civ3/ui/ui_styles.h"
#include "civ3/ui/main_screen.h"
#include "civ3/guest/override.h"

namespace {
namespace source_literals {

CIV3_STRING(str_credits_art_dir, "art\\credits\\");
CIV3_STRING(str_credits_background, "art\\Credits\\credits_BACKGROUND.pcx");
CIV3_STRING(str_credits_bink, "art\\Credits\\bink64.pcx");
CIV3_STRING(str_credits_complete_back, "art\\Credits\\Complete_Credit_Back.pcx");
CIV3_STRING(str_credits_file, "Text\\complete_credits.txt");
CIV3_STRING(str_credits_mss, "art\\Credits\\mss64.pcx");
CIV3_STRING(str_credits_section, "CREDITS");
CIV3_STRING(str_credits_xcredit, "XCREDIT");

} // namespace source_literals
} // namespace

#include "platform/input.h"
#include "platform/timer.h"
#include "civ3/crt/runtime.h"
#include "civ3/game/labels.h"
#include "civ3/game/paths.h"
#include "civ3/game/scenario.h"
#include "civ3/ui/game_popup.h"
#include "civ3/game/state.h"
#include "civ3/ui/state.h"

#include <cstring>

namespace civ3::ui {

namespace {

constexpr int32_t first_scrolled = 0x54;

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

gaddr<char> label_text(uint32_t offset) {
	const gaddr<const char> line = civ3::text_labels()[offset / ::civ3::labels::original_pointer_size].get();
	return civ3::engine::text_buffer_check_ptr(civ3::the_text_buffer(), line);
}

} // namespace

void credits_free(Credits self) {
	for (uint32_t k = 0; k < 0x200; ++k) {
		if (const gaddr<char> block = self.stack()[k].get()) {
			civ3::crt::free(block);
			self.stack()[k] = nullptr;
		}
	}
	for (const uint32_t k : {0u, 2u, 1u, 3u}) {
		if (const Sprite sprite = *self.sprites()[k]) {
			sprite.delete_vector(1);
			self.sprites()[k] = nullptr;
		}
	}
	while (const CreditsEntry entry = *self.entries()) {
		self.entries() = entry.next().get();
		civ3::ui::credits_entry_destruct(entry);
		civ3::crt::operator_delete(entry.ptr());
	}
	self.count() = 0;
	self.scrolled() = first_scrolled;
}

void credits_set_up(Credits self) {
	const int32_t y = static_cast<int32_t>(static_cast<uint32_t>(civ3::the_scenario().screen_height().get()) - static_cast<uint32_t>(screen_h)) / 2;
	const int32_t x = static_cast<int32_t>(static_cast<uint32_t>(civ3::the_scenario().screen_width().get()) - static_cast<uint32_t>(screen_w)) / 2;
	civ3::engine::window_create(self.as<civ3::Form>(), static_cast<uint32_t>(x), static_cast<uint32_t>(y), static_cast<uint32_t>(screen_w), static_cast<uint32_t>(screen_h), nullptr, 0, civ3::Window(0), civ3::Window(0), engine::WindowFrameMetrics(0));
	self.scrolled() = first_scrolled;
	self.ticked() = 0;
	const DrawingFont font = civ3::ui::font_get(static_cast<int32_t>(scroll_font), 0);
	self.scroll_font() = font;
	const int32_t extra = font.extra_height();
	self.line_height() = extra < 0 ? font.line_height().get() : font.baseline_height() + extra;
	const Button button = self.button_59c();
	button_create(button, gaddr<const char>(nullptr), 0, 0x3b8, 0x2ce, 0x48, 0x30, self.ptr(), 0u);
	for (uint32_t k = 0; k < 3; ++k) button.images()[k] = advisor_close_sprites()[k];
	civ3::temp_str().bytes()[0] = 0;
	civ3::bytes_of(civ3::temp_str()).strcpy(Bytes(label_text(labels::exit_word)));
	button_set_tooltip(button, civ3::temp_str().ptr().as<const char>());
	button.as<::civ3::Window>().close();
	civ3::engine::surface_set_font(self.form().surface(), civ3::DrawingFont(self.scroll_font().get()), civ3::DrawingFont(0), civ3::DrawingFont(0), civ3::DrawingFont(0));
}

void credits_load(Credits self) {
	// Original frame: 12-byte SEH record, 0x2c4-byte locals (Surface at esp+0x1c = entry_esp-0x2c4),
	// and four saved registers (total depth 0x2e0).
	civ3::storage_t<Surface> surf_storage{};
	const Surface surf = civ3::local_view<Surface>(surf_storage);
	const auto resolve = [&](gaddr<const char> name) {
		return paths::scenario_resolve(the_scenario(), gaddr<const char>(name), true);
	};
	const auto read_pcx = [&](gaddr<const char> name) {
		const gaddr<char> path = resolve(name);
		civ3::engine::pcx_read(surf, path, civ3::Palette::none(), 0, 0x100, 1);
	};
	const auto copy_surface_sized = [&](Sprite sprite) {
		const Surface s = surf;
		int32_t h = 0, w = 0;
		if (const JglSurface jgl = *s.jgl_surface()) {
			h = static_cast<int32_t>(jgl.height());
			if (const JglSurface jgl2 = *s.jgl_surface()) w = static_cast<int32_t>(jgl2.width());
		}
		civ3::engine::sprite_copy_surface(sprite, surf, 0, 0, static_cast<uint32_t>(w), static_cast<uint32_t>(h), 1, 1);
	};
	const auto load_logo = [&](uint32_t index, gaddr<const char> name) {
		read_pcx(name);
		if (self.sprites()[index]) return;
		const Sprite mem = Sprite(crt::operator_new(Sprite::size).as<Sprite>());
		const Sprite sprite = mem ? civ3::engine::sprite_construct(mem) : Sprite::none();
		self.sprites()[index] = sprite;
		copy_surface_sized(*self.sprites()[index]);
	};

	civ3::engine::surface_construct(surf);
	self.count() = 0;
	self.entries() = 0;
	credits_free(self);

	read_pcx(::source_literals::str_credits_complete_back.ptr());
	civ3::engine::sprite_copy_surface(self.sprite_1498(), surf, 0, 0, static_cast<uint32_t>(screen_w), static_cast<uint32_t>(screen_h), 1, 1);

	read_pcx(::source_literals::str_credits_background.ptr());
	if (!self.sprites()[0]) {
		const Sprite mem = Sprite(crt::operator_new(Sprite::size).as<Sprite>());
		const Sprite sprite = mem ? civ3::engine::sprite_construct(mem) : Sprite::none();
		self.sprites()[0] = sprite;
		civ3::engine::sprite_copy_surface(sprite, surf, 0, 0, static_cast<uint32_t>(screen_w), static_cast<uint32_t>(screen_h), 1, 1);
	}

	load_logo(bink_logo, ::source_literals::str_credits_bink.ptr());
	load_logo(mss_logo, ::source_literals::str_credits_mss.ptr());

	const gaddr<char> xcredit_path = resolve(::source_literals::str_credits_file.ptr());
	if (civ3::engine::text_open(xcredit_path, ::source_literals::str_credits_xcredit.ptr()) == 0) {
		CreditsEntry tail = CreditsEntry::none();
		for (gaddr<char> line = civ3::engine::text_read_line(); Bytes(line).at<uint8_t>(0).get() != 0;
		     line = civ3::engine::text_read_line()) {
			if (Bytes(line).at<uint8_t>(0).get() == '#') break;
			const int32_t len = static_cast<int32_t>(Bytes(line).str().size());
			int32_t first_sep = 0;
			while (first_sep < len && Bytes(line + static_cast<uint32_t>(first_sep)).at<uint8_t>(0).get() != ';') ++first_sep;
			if (first_sep >= len) break;
			Bytes(line + static_cast<uint32_t>(first_sep)).at<uint8_t>(0) = 0;
			const gaddr<char> first_line = line;
			const gaddr<char> second_line = line + static_cast<uint32_t>(first_sep + 1);
			const int32_t rem = len - (first_sep + 1);
			int32_t second_sep = 0;
			while (second_sep < rem && Bytes(second_line + static_cast<uint32_t>(second_sep)).at<uint8_t>(0).get() != ';') ++second_sep;
			if (second_sep >= rem) break;
			Bytes(second_line + static_cast<uint32_t>(second_sep)).at<uint8_t>(0) = 0;
			const gaddr<char> art_name = second_line + static_cast<uint32_t>(second_sep + 1);

			civ3::temp_str().bytes()[0] = 0;
			civ3::bytes_of(civ3::temp_str()).strcpy(Bytes(::source_literals::str_credits_art_dir.ptr()));
			Bytes(civ3::temp_str().ptr() + static_cast<uint32_t>(civ3::bytes_of(civ3::temp_str()).str().size())).strcpy(Bytes(art_name));
			read_pcx(civ3::temp_str().ptr());

			const CreditsEntry mem = CreditsEntry(crt::operator_new(CreditsEntry::size).as<CreditsEntry>());
			if (mem) civ3::engine::sprite_construct(mem.sprite());
			if (self.entries()) {
				tail.next() = mem;
			} else {
				self.entries() = mem;
			}
			tail = mem;
			const CreditsEntry entry = tail;
			civ3::bytes_of(entry.first_line()).strcpy(Bytes(first_line));
			civ3::bytes_of(entry.second_line()).strcpy(Bytes(second_line));
			copy_surface_sized(entry.sprite());
			entry.next() = 0;
		}
	}

	civ3::engine::surface_release(surf);

	const gaddr<char> credits_path = resolve(::source_literals::str_credits_file.ptr());
	if (civ3::engine::text_open(credits_path, ::source_literals::str_credits_section.ptr()) == 0) {
		self.max_line_width() = 0;
		for (gaddr<char> line = civ3::engine::text_read_line(); Bytes(line).at<uint8_t>(0).get() != '#';
		     line = civ3::engine::text_read_line()) {
			const gaddr<const char> raw = civ3::prefs_value().get();
			const gaddr<void> block = civ3::crt::malloc(static_cast<uint32_t>(Bytes(raw).str().size()) + 1);
			self.stack()[self.count().get()] = block.as<char>();
			const gaddr<char> stored = self.stack()[self.count().get()].get();
			if (stored) {
				self.count() = self.count() + 1;
				Bytes(stored).strcpy(Bytes(civ3::prefs_value().get()));
				// Original uses a max() macro (0x004f7d00..0x004f7d3a) that evaluates
				// font_text_width a second time when max_line_width <= width.
				const gaddr<char> saved = self.stack()[self.count() - 1].get();
				const int32_t cur_max = self.max_line_width();
				const int32_t w = static_cast<int32_t>(
				    civ3::engine::font_text_width(civ3::DrawingFont(self.scroll_font().get()), saved));
				if (cur_max > w) {
					self.max_line_width() = cur_max;
				} else {
					const gaddr<char> saved2 = self.stack()[self.count() - 1].get();
					self.max_line_width() = static_cast<int32_t>(
					    civ3::engine::font_text_width(civ3::DrawingFont(self.scroll_font().get()), saved2));
				}
			}
		}
		civ3::engine::text_close();
	}

	civ3::engine::surface_destruct(surf);
}

void credits_draw(Credits self) {
	// Its local that the original passes on: the scroll's clip.
	civ3::storage_t<Clip> clip_storage{};
	const Clip clip = civ3::local_view<Clip>(clip_storage);
	const Surface surface = self.form().surface();
	const auto now = [&] { return platform::timer::milliseconds(); };
	const auto font = [&](uint32_t size) { return civ3::ui::font_get(static_cast<int32_t>(size), 0); };
	const auto colour = [&](uint32_t value) { civ3::engine::surface_set_style0(surface, value, none, 2, 2); };
	// A share or a level of the grey, by an int of ms times its constant.
	const auto times = [](int32_t ms, double by) { return static_cast<double>(ms) * by; };
	const auto level = [](double v) { return static_cast<uint8_t>(civ3::ftol(v)); };
	const auto sprite = [&](uint32_t k) { return Sprite(self.sprites()[k].get()); };
	const auto centred_x = [&](const Sprite& s) { return (screen_w - s.trimmed_width()) / 2; };

	civ3::engine::surface_set_font(surface, font(scroll_font), civ3::DrawingFont(0), civ3::DrawingFont(0), civ3::DrawingFont(0));
	colour(white);
	if (self.stage() == scroll) civ3::engine::sprite_draw(self.sprite_1498(), surface, 0, 0, civ3::Palette(0));
	// The first line shown and its y: those scrolled off the top gone.
	int32_t y = screen_h - self.scrolled();
	const int32_t line_height = self.line_height();
	int32_t first = 0;
	if (y <= static_cast<int32_t>(0u - static_cast<uint32_t>(line_height))) {
		if (line_height == 0) divide_error("credits_draw");
		first = static_cast<int32_t>(0u - static_cast<uint32_t>(y / line_height));
		y %= line_height;
	}

	if (self.stage() == pictures) {
		civ3::engine::sprite_draw(self.sprite_1498(), surface, 0, 0, civ3::Palette(0));
		const auto end_pictures = [&] {
			self.stage() = scroll_start;
			self.started() = now();
		};
		if (now() - self.started() <= static_cast<uint32_t>(first_wait)) return;
		CreditsEntry entry = *self.entries();
		for (int32_t n = self.entry_shown(); n != 0; --n) {
			if (!entry) return end_pictures();
			entry = *entry.next();
		}
		if (!entry) return end_pictures();
		int32_t shown = self.entry_shown();
		int32_t t = static_cast<int32_t>(now() + (0u - static_cast<uint32_t>(first_wait) - static_cast<uint32_t>(shown) * static_cast<uint32_t>(entry_time) - self.started()));
		if (t > crossfade_end) {
			entry = *entry.next();
			t -= entry_time;
			self.entry_shown() = shown + 1;
		}
		if (!entry) return end_pictures();
		const auto odd = [&] { return (self.entry_shown() & 1) != 0; };
		// An entry's two lines at its side's place (`near` for the side of
		// the entry shown, else the other).
		const auto lines = [&](CreditsEntry e, bool near) {
			// The lines go at the left beside a picture at the right.
			const bool left = odd() == near;
			const int32_t x = left ? text_left_x : text_right_x;
			const DrawingFont first_line_font = font(first_font);
			if (e)
				civ3::engine::surface_draw_text_centered_at_with_font(surface, first_line_font, e.first_line().ptr(), static_cast<uint32_t>(x), static_cast<uint32_t>(text_y + (left ? text_side_step : 0)), static_cast<uint32_t>(static_cast<int32_t>(civ3::bytes_of(e).str().size())));
			const bool second_left = odd() == near;
			const int32_t second_x = second_left ? text_left_x : text_right_x;
			const DrawingFont second = font(second_font);
			const gaddr<char> line = e.second_line().ptr();
			if (!line) return;
			civ3::engine::surface_draw_text_centered_at_with_font(surface, second, line, static_cast<uint32_t>(second_x), static_cast<uint32_t>(text_second_y + (second_left ? text_side_step : 0)), static_cast<uint32_t>(static_cast<int32_t>(Bytes(line).str().size())));
		};
		const auto side_x = [&](bool right) { return right ? right_x : left_x; };
		const auto side_y = [&](bool right) { return right ? right_y : left_y; };
		if (t < fade_time) {
			// Faded in, at the left whichever entry it is.
			civ3::engine::sprite_draw_tinted(entry.sprite(), surface, static_cast<uint32_t>(left_x), static_cast<uint32_t>(left_y), float_bits(times(t, per_ms)), civ3::Palette(0), 0);
			const uint8_t g = level(times(t, grey_per_ms));
			if (g <= darkest) return;
			colour(grey(g));
			lines(entry, true);
			return;
		}
		if (t < entry_time) {
			civ3::engine::sprite_draw(entry.sprite(), surface, static_cast<uint32_t>(side_x(odd())), static_cast<uint32_t>(side_y(odd())), civ3::Palette(0));
			lines(entry, true);
			return;
		}
		// The crossfade: this one out, the next in at the other side.
		const int32_t left_ms = crossfade_end - t;
		const double out = times(left_ms, per_ms);
		civ3::engine::sprite_draw_tinted(entry.sprite(), surface, static_cast<uint32_t>(side_x(odd())), static_cast<uint32_t>(side_y(odd())), float_bits(out), civ3::Palette(0), 0);
		const uint8_t g = level(times(left_ms, grey_per_ms));
		if (g > darkest) {
			colour(grey(g));
			lines(entry, true);
		}
		const CreditsEntry next = CreditsEntry(entry.next().get());
		if (!next) return;
		civ3::engine::sprite_draw_tinted(next.sprite(), surface, static_cast<uint32_t>(side_x(!odd())), static_cast<uint32_t>(side_y(!odd())), float_bits(times(t - entry_time, per_ms)), civ3::Palette(0), 0);
		const uint8_t g2 = level((opaque - out) * grey_per_share);
		if (g2 <= darkest) return;
		colour(grey(g2));
		lines(*entry.next(), false);
		return;
	}
	if (self.stage() == scroll_start) {
		civ3::engine::sprite_draw(self.sprite_1498(), surface, 0, 0, civ3::Palette(0));
		self.stage() = scroll;
		self.started() = now();
		self.scrolled() = first_scrolled;
		return;
	}
	if (first < self.count()) {
		for (const auto& [k, v] : {std::pair{0u, clip_left}, std::pair{1u, 0}, std::pair{2u, clip_right}, std::pair{3u, screen_h}})
			civ3::bytes_of(clip).at<int32_t>(4 * k) = v;
		civ3::engine::surface_set_clip(surface, clip);
		for (int32_t line = first; y < screen_h; ++line) {
			if (line >= self.count() || line < 0) break;
			const auto text = [&] { return self.stack()[line].get(); };
			const auto is = [&](const char* s) { return Bytes(text()).str() == s; };
			if (Bytes(text()).at<uint8_t>(0).get() && !is("$bink") && !is("$mss") && text())
				civ3::engine::surface_draw_text_centered(surface, text(), 0, static_cast<uint32_t>(y), static_cast<uint32_t>(screen_w), static_cast<uint32_t>(static_cast<int32_t>(Bytes(text()).str().size())));
			if (Bytes(text()).at<uint8_t>(0).get() && is("$bink"))
				civ3::engine::sprite_draw_direct(sprite(bink_logo), surface, static_cast<uint32_t>(centred_x(sprite(bink_logo))), static_cast<uint32_t>(y), civ3::Palette(0));
			if (Bytes(text()).at<uint8_t>(0).get() && is("$mss"))
				civ3::engine::sprite_draw(sprite(mss_logo), surface, static_cast<uint32_t>(centred_x(sprite(mss_logo))), static_cast<uint32_t>(y), civ3::Palette(0));
			y += self.line_height();
		}
		if (const JglSurface jgl = *surface.jgl_surface()) jgl.reset_clip();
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
	while (platform::input::show_cursor(false) >= 0) {
	}
	if (civ3::engine::window_shown(self.button_59c().as<civ3::Window>())) self.button_59c().as<::civ3::Window>().close();
	if (self.stage() == scroll) {
		self.stage() = background_fade;
		self.step_time() = now();
		return;
	}
	if (self.stage() != background_fade) return;
	if (now() - self.step_time() <= step_ms) return;
	const double alpha = static_cast<double>(self.alpha().get());
	if (alpha == fade_step) {
		self.alpha() = 0.0f;
		self.done() = 1;
		return;
	}
	engine::form_clear(self.form(), black);
	civ3::engine::sprite_draw_tinted(self.sprite_1498(), surface, 0, 0, std::bit_cast<uint32_t>(self.alpha().get()), civ3::Palette(0), 0);
	self.alpha() = static_cast<float>(static_cast<double>(self.alpha().get()) - fade_step);
	self.step_time() = now();
}

void credits_paint(Credits self) {
	if (!self.stage()) return;
	const int32_t h = static_cast<int32_t>(civ3::engine::surface_line_height(self.form().surface()));
	self.scrolled() = self.scrolled() + h / 8;
	credits_draw(self);
}

uint32_t credits_key(Credits self, int32_t, int32_t key) {
	constexpr int32_t escape = 0x1b, enter = 0xd;
	if (key == escape || key == enter) self.done() = 1;
	return 1;
}

uint32_t credits_command(Credits self, int32_t id) {
	if (id == 0) self.done() = 1;
	return static_cast<uint32_t>(id);
}

void credits_run(Credits self) {
	// The sound of its opening and its close, and the time between ticks (ms):
	// a tick comes once more than this passed since the last.
	constexpr uint32_t whoosh = 0x15, tick_ms = 0x32;
	const auto now = [&] { return platform::timer::milliseconds(); };
	const auto drain = [&] {
		civ3::engine::pump_mouse();
		civ3::engine::pump_keyboard();
		civ3::engine::flush_paint_messages();
	};
	credits_set_up(self);
	civ3::engine::window_show(self.as<civ3::Window>());
	civ3::game::play_sound_effect(whoosh);
	self.done() = 0;
	credits_load(self);
	self.stage() = 0;
	self.alpha() = 1.0f;
	window_open(self.form().window(), 0u);
	self.button_59c().as<::civ3::Window>().open(0);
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
			self.as<::civ3::Window>().refresh();
			drain();
		} else {
			// The only change from the original, which spins on the clock
			// here (0x004f8a96, 0x004f8ac4) until the test holds.
			platform::timer::wait_until(spins::Proven::credits_run_tick, self.ticked() + tick_ms + 1);
		}
	}
	civ3::game::play_sound_effect(whoosh);
	self.as<::civ3::Window>().close();
	civ3::engine::form_reset(self.as<civ3::Form>());
	civ3::engine::window_show(civ3::the_main_screen().as<civ3::Window>());
	while (platform::input::show_cursor(true) < 0) {
	}
}

void credits_entry_destruct(CreditsEntry entry) {
	const Sprite sprite = entry.sprite();
	sprite.vtable() = CIV3_VTABLE(sprite_vtable);
	engine::sprite_release(sprite);
}

} // namespace civ3::ui

// Its destructor (0x004f8b20): its vtables, its form reset, then its
// members' destructors, the last first, its buttons' and its sprite's
// inlined.
uint32_t civ3::ui::credits_destruct(const civ3::Credits self) {
	self.form().window().vtable() = CIV3_VTABLE(credits_vtable);
	self.form().surface().vtable() = CIV3_VTABLE(credits_part_vtable);
	civ3::engine::form_reset(self.as<civ3::Form>());
	civ3::engine::timer_destruct(civ3::cast<civ3::EngineTimer>(self.timer()));
	civ3::ui::button_destruct(self.button_1cf4());
	civ3::engine::surface_destruct(self.surface_1a3c());
	civ3::engine::form_destruct(self.form_14c4());
	self.sprite_1498().vtable() = CIV3_VTABLE(sprite_vtable);
	civ3::engine::sprite_release(self.sprite_1498());
	civ3::ui::button_destruct(self.button_59c());
	return civ3::engine::form_destruct(self.as<civ3::Form>());
}
// Its scalar deleting destructor, slot 0 of its vtable, and the same from its
// surface's (slot 0xc), which `this` 0x274 into the form is.
civ3::Credits civ3::ui::credits_delete(civ3::Credits self, uint32_t flags) {
	civ3::ui::credits_destruct(self);
	if (flags & 1) civ3::crt::operator_delete(self.ptr());
	return self;
}
civ3::Credits civ3::ui::credits_delete_from_surface(civ3::Surface surface, uint32_t flags) {
	return civ3::ui::credits_delete(civ3::Form::from_surface(surface).as<civ3::Credits>(), flags);
}
