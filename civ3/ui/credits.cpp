#include "civ3/engine/native/form_fill.h"
#include "civ3/ui/native/credits.h"
#include "civ3/game/prefs.h"
#include "civ3/ui/front_end.h"
#include "civ3/guest/code.h"
#include "civ3/guest/frame.h"
#include "civ3/guest/bytes.h"
#include "civ3/engine/native/drawing.h"
#include "civ3/engine/native/files.h"
#include "civ3/engine/native/fonts.h"
#include "civ3/engine/native/form.h"
#include "civ3/engine/native/message_pump.h"
#include "civ3/engine/native/sprites.h"
#include "civ3/engine/native/startup.h"
#include "civ3/engine/native/surface.h"
#include "civ3/engine/native/text_alignment.h"
#include "civ3/engine/native/text_fields.h"
#include "civ3/engine/native/timer.h"
#include "civ3/engine/native/window_create.h"
#include "civ3/game/audio.h"
#include "civ3/ui/controls.h"
// The credits' screen (civ3/include/civ3/ui/credits.h): its loaded parts
// let go of, its frames, its input and its end.

#include "civ3/engine/flc.h"
#include "civ3/ui/native/ui_styles.h"
#include "civ3/engine/files.h"
#include "civ3/ui/main_screen.h"
#include "civ3/ui/native/credits.h"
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


namespace civ3::ui {

namespace {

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

gaddr<char> label_text(rc::Cpu& c, uint32_t depth, uint32_t offset) {
	const gaddr<const char> line = civ3::text_labels(c)[offset / ::civ3::labels::original_pointer_size].get();
	return civ3::direct_at<civ3::engine::text_buffer_check_ptr>(c, depth, civ3::the_text_buffer(c), line);
}

} // namespace

void credits_free(rc::Cpu& c, Credits self) {
	constexpr uint32_t depth = 0x10;
	for (uint32_t k = 0; k < 0x200; ++k) {
		if (const gaddr<char> block = self.stack()[k].get()) {
			civ3::direct_at<civ3::crt::free>(c, depth, block);
			self.stack()[k] = nullptr;
		}
	}
	for (const uint32_t k : {0u, 2u, 1u, 3u}) {
		if (const Sprite sprite = *self.sprites()[k]) {
			sprite.delete_vector_at(c, depth, 1);
			self.sprites()[k] = nullptr;
		}
	}
	while (const CreditsEntry entry = *self.entries()) {
		self.entries() = entry.next().get();
		civ3::direct_at<civ3::ui::credits_entry_destruct>(c, depth, entry);
		civ3::direct_at<civ3::crt::operator_delete>(c, depth, entry.ptr());
	}
	self.count() = 0;
	self.scrolled() = first_scrolled;
}

void credits_set_up(rc::Cpu& c, Credits self) {
	const int32_t y = static_cast<int32_t>(static_cast<uint32_t>(civ3::the_scenario(c).screen_height().get()) - u32(screen_h)) / 2;
	const int32_t x = static_cast<int32_t>(static_cast<uint32_t>(civ3::the_scenario(c).screen_width().get()) - u32(screen_w)) / 2;
	civ3::direct<civ3::engine::window_create>(c, self.as<civ3::Form>(), u32(x), u32(y), u32(screen_w), u32(screen_h), nullptr, 0, civ3::Window(c, 0), civ3::Window(c, 0), engine::WindowFrameMetrics(c, 0));
	self.scrolled() = first_scrolled;
	self.ticked() = 0;
	const DrawingFont font = civ3::ui::font_get_at(c, 0, static_cast<int32_t>(scroll_font), 0, 0);
	self.scroll_font() = font;
	const int32_t extra = font.extra_height();
	self.line_height() = extra < 0 ? font.line_height().get() : font.baseline_height() + extra;
	const Button button = self.button_59c();
	direct<button_create>(c, button, gaddr<const char>(nullptr), 0, 0x3b8, 0x2ce, 0x48, 0x30, self.ptr(), 0u);
	for (uint32_t k = 0; k < 3; ++k) button.images()[k] = advisor_close_sprites(c)[k];
	civ3::temp_str(c).bytes()[0] = 0;
	civ3::bytes_of(civ3::temp_str(c)).strcpy(Bytes(c, label_text(c, 0, labels::exit_word)));
	direct<button_set_tooltip>(c, button, civ3::temp_str(c).ptr().as<const char>());
	button.as<::civ3::Window>().close(c);
	civ3::direct<civ3::engine::surface_set_font>(c, self.form().surface(), civ3::DrawingFont(c, self.scroll_font().get()), civ3::DrawingFont(c, 0), civ3::DrawingFont(c, 0), civ3::DrawingFont(c, 0));
}

void credits_load(rc::Cpu& c, Credits self) {
	// Original frame: 12-byte SEH record, 0x2c4-byte locals (Surface at esp+0x1c = entry_esp-0x2c4),
	// and four saved registers (total depth 0x2e0).
	constexpr uint32_t depth = 0x2e0;
	civ3::storage_t<Surface> surf_storage{};
	const Surface surf = civ3::local_view<Surface>(surf_storage);
	const auto resolve = [&](gaddr<const char> name) {
		return direct_at<paths::scenario_resolve>(c, depth, the_scenario(c), gaddr<const char>(name), true);
	};
	const auto read_pcx = [&](gaddr<const char> name) {
		const gaddr<char> path = resolve(name);
		civ3::direct_at<civ3::engine::pcx_read>(c, depth, surf, path, civ3::Palette::none(c), 0, 0x100, 1);
	};
	const auto copy_surface_sized = [&](Sprite sprite) {
		const Surface s = surf;
		int32_t h = 0, w = 0;
		if (const JglSurface jgl = *s.jgl_surface()) {
			h = static_cast<int32_t>(jgl.height_at(c, depth));
			if (const JglSurface jgl2 = *s.jgl_surface()) w = static_cast<int32_t>(jgl2.width_at(c, depth));
		}
		civ3::direct_at<civ3::engine::sprite_copy_surface>(c, depth, sprite, surf, 0, 0, u32(w), u32(h), 1, 1);
	};
	const auto load_logo = [&](uint32_t index, gaddr<const char> name) {
		read_pcx(name);
		if (self.sprites()[index]) return;
		const Sprite mem = Sprite(c, direct_at<crt::operator_new>(c, depth, Sprite::size).as<Sprite>());
		const Sprite sprite = mem ? civ3::direct_at<civ3::engine::sprite_construct>(c, depth, mem) : Sprite::none(c);
		self.sprites()[index] = sprite;
		copy_surface_sized(*self.sprites()[index]);
	};

	civ3::direct_at<civ3::engine::surface_construct>(c, depth, surf);
	self.count() = 0;
	self.entries() = 0;
	direct_at<credits_free>(c, depth, self);

	read_pcx(::source_literals::str_credits_complete_back.ptr());
	civ3::direct_at<civ3::engine::sprite_copy_surface>(c, depth, self.sprite_1498(), surf, 0, 0, u32(screen_w), u32(screen_h), 1, 1);

	read_pcx(::source_literals::str_credits_background.ptr());
	if (!self.sprites()[0]) {
		const Sprite mem = Sprite(c, direct_at<crt::operator_new>(c, depth, Sprite::size).as<Sprite>());
		const Sprite sprite = mem ? civ3::direct_at<civ3::engine::sprite_construct>(c, depth, mem) : Sprite::none(c);
		self.sprites()[0] = sprite;
		civ3::direct_at<civ3::engine::sprite_copy_surface>(c, depth, sprite, surf, 0, 0, u32(screen_w), u32(screen_h), 1, 1);
	}

	load_logo(bink_logo, ::source_literals::str_credits_bink.ptr());
	load_logo(mss_logo, ::source_literals::str_credits_mss.ptr());

	const gaddr<char> xcredit_path = resolve(::source_literals::str_credits_file.ptr());
	if (civ3::direct_at<civ3::engine::text_open>(c, depth, xcredit_path, ::source_literals::str_credits_xcredit.ptr()) == 0) {
		CreditsEntry tail = CreditsEntry::none(c);
		for (gaddr<char> line = civ3::direct_at<civ3::engine::text_read_line>(c, depth); Bytes(c, line).at<uint8_t>(0).get() != 0;
		     line = civ3::direct_at<civ3::engine::text_read_line>(c, depth)) {
			if (Bytes(c, line).at<uint8_t>(0).get() == '#') break;
			const int32_t len = static_cast<int32_t>(Bytes(c, line).str().size());
			int32_t first_sep = 0;
			while (first_sep < len && Bytes(c, line + u32(first_sep)).at<uint8_t>(0).get() != ';') ++first_sep;
			if (first_sep >= len) break;
			Bytes(c, line + u32(first_sep)).at<uint8_t>(0) = 0;
			const gaddr<char> first_line = line;
			const gaddr<char> second_line = line + u32(first_sep + 1);
			const int32_t rem = len - (first_sep + 1);
			int32_t second_sep = 0;
			while (second_sep < rem && Bytes(c, second_line + u32(second_sep)).at<uint8_t>(0).get() != ';') ++second_sep;
			if (second_sep >= rem) break;
			Bytes(c, second_line + u32(second_sep)).at<uint8_t>(0) = 0;
			const gaddr<char> art_name = second_line + u32(second_sep + 1);

			civ3::temp_str(c).bytes()[0] = 0;
			civ3::bytes_of(civ3::temp_str(c)).strcpy(Bytes(c, ::source_literals::str_credits_art_dir.ptr()));
			Bytes(c, civ3::temp_str(c).ptr() + u32(civ3::bytes_of(civ3::temp_str(c)).str().size())).strcpy(Bytes(c, art_name));
			read_pcx(civ3::temp_str(c).ptr());

			const CreditsEntry mem = CreditsEntry(c, direct_at<crt::operator_new>(c, depth, CreditsEntry::size).as<CreditsEntry>());
			if (mem) civ3::direct_at<civ3::engine::sprite_construct>(c, depth, mem.sprite());
			if (self.entries()) {
				tail.next() = mem;
			} else {
				self.entries() = mem;
			}
			tail = mem;
			const CreditsEntry entry = tail;
			civ3::bytes_of(entry.first_line()).strcpy(Bytes(c, first_line));
			civ3::bytes_of(entry.second_line()).strcpy(Bytes(c, second_line));
			copy_surface_sized(entry.sprite());
			entry.next() = 0;
		}
	}

	civ3::direct_at<civ3::engine::surface_release>(c, depth, surf);

	const gaddr<char> credits_path = resolve(::source_literals::str_credits_file.ptr());
	if (civ3::direct_at<civ3::engine::text_open>(c, depth, credits_path, ::source_literals::str_credits_section.ptr()) == 0) {
		self.max_line_width() = 0;
		for (gaddr<char> line = civ3::direct_at<civ3::engine::text_read_line>(c, depth); Bytes(c, line).at<uint8_t>(0).get() != '#';
		     line = civ3::direct_at<civ3::engine::text_read_line>(c, depth)) {
			const gaddr<const char> raw = civ3::prefs::value(c).get();
			const gaddr<void> block = civ3::direct_at<civ3::crt::malloc>(c, depth, u32(Bytes(c, raw).str().size()) + 1);
			self.stack()[u32(self.count().get())] = block.as<char>();
			const gaddr<char> stored = self.stack()[u32(self.count().get())].get();
			if (stored) {
				self.count() = self.count() + 1;
				Bytes(c, stored).strcpy(Bytes(c, civ3::prefs::value(c).get()));
				// Original uses a max() macro (0x004f7d00..0x004f7d3a) that evaluates
				// font_text_width a second time when max_line_width <= width.
				const gaddr<char> saved = self.stack()[u32(self.count() - 1)].get();
				const int32_t cur_max = self.max_line_width();
				const int32_t w = static_cast<int32_t>(
				    civ3::direct_at<civ3::engine::font_text_width>(c, depth, civ3::DrawingFont(c, self.scroll_font().get()), saved));
				if (cur_max > w) {
					self.max_line_width() = cur_max;
				} else {
					const gaddr<char> saved2 = self.stack()[u32(self.count() - 1)].get();
					self.max_line_width() = static_cast<int32_t>(
					    civ3::direct_at<civ3::engine::font_text_width>(c, depth, civ3::DrawingFont(c, self.scroll_font().get()), saved2));
				}
			}
		}
		civ3::direct_at<civ3::engine::text_close>(c, depth);
	}

	civ3::direct_at<civ3::engine::surface_destruct>(c, depth, surf);
}

void credits_draw(rc::Cpu& c, Credits self) {
	// Its local that the original passes on: the scroll's clip.
	constexpr uint32_t depth = 0x3c;
	civ3::storage_t<Clip> clip_storage{};
	const Clip clip = civ3::local_view<Clip>(clip_storage);
	const Surface surface = self.form().surface();
	const auto now = [&] { return platform_at<platform::timer::milliseconds>(c, depth); };
	const auto font = [&](uint32_t size) { return civ3::ui::font_get_at(c, depth, static_cast<int32_t>(size), 0, 0); };
	const auto colour = [&](uint32_t value) { civ3::direct_at<civ3::engine::surface_set_style0>(c, depth, surface, value, none, 2, 2); };
	// A share or a level of the grey, by an int of ms times its constant.
	const auto times = [](int32_t ms, double by) { return static_cast<double>(ms) * by; };
	const auto level = [](double v) { return static_cast<uint8_t>(civ3::ftol(v)); };
	const auto sprite = [&](uint32_t k) { return Sprite(c, self.sprites()[k].get()); };
	const auto centred_x = [&](const Sprite& s) { return (screen_w - s.trimmed_width()) / 2; };

	civ3::direct_at<civ3::engine::surface_set_font>(c, depth, surface, font(scroll_font), civ3::DrawingFont(c, 0), civ3::DrawingFont(c, 0), civ3::DrawingFont(c, 0));
	colour(white);
	if (self.stage() == scroll) civ3::direct_at<civ3::engine::sprite_draw>(c, depth, self.sprite_1498(), surface, 0, 0, civ3::Palette(c, 0));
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
		civ3::direct_at<civ3::engine::sprite_draw>(c, depth, self.sprite_1498(), surface, 0, 0, civ3::Palette(c, 0));
		const auto end_pictures = [&] {
			self.stage() = scroll_start;
			self.started() = now();
		};
		if (now() - self.started() <= u32(first_wait)) return;
		CreditsEntry entry = *self.entries();
		for (int32_t n = self.entry_shown(); n != 0; --n) {
			if (!entry) return end_pictures();
			entry = *entry.next();
		}
		if (!entry) return end_pictures();
		int32_t shown = self.entry_shown();
		int32_t t = static_cast<int32_t>(now() + (0u - u32(first_wait) - u32(shown) * u32(entry_time) - self.started()));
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
				civ3::direct_at<civ3::engine::surface_draw_text_centered_at_with_font>(c, depth, surface, first_line_font, e.first_line().ptr(), u32(x), u32(text_y + (left ? text_side_step : 0)), u32(static_cast<int32_t>(civ3::bytes_of(e).str().size())));
			const bool second_left = odd() == near;
			const int32_t second_x = second_left ? text_left_x : text_right_x;
			const DrawingFont second = font(second_font);
			const gaddr<char> line = e.second_line().ptr();
			if (!line) return;
			civ3::direct_at<civ3::engine::surface_draw_text_centered_at_with_font>(c, depth, surface, second, line, u32(second_x), u32(text_second_y + (second_left ? text_side_step : 0)), u32(static_cast<int32_t>(Bytes(c, line).str().size())));
		};
		const auto side_x = [&](bool right) { return right ? right_x : left_x; };
		const auto side_y = [&](bool right) { return right ? right_y : left_y; };
		if (t < fade_time) {
			// Faded in, at the left whichever entry it is.
			civ3::direct_at<civ3::engine::sprite_draw_tinted>(c, depth, entry.sprite(), surface, u32(left_x), u32(left_y), float_bits(times(t, per_ms)), civ3::Palette(c, 0), 0);
			const uint8_t g = level(times(t, grey_per_ms));
			if (g <= darkest) return;
			colour(grey(g));
			lines(entry, true);
			return;
		}
		if (t < entry_time) {
			civ3::direct_at<civ3::engine::sprite_draw>(c, depth, entry.sprite(), surface, u32(side_x(odd())), u32(side_y(odd())), civ3::Palette(c, 0));
			lines(entry, true);
			return;
		}
		// The crossfade: this one out, the next in at the other side.
		const int32_t left_ms = crossfade_end - t;
		const double out = times(left_ms, per_ms);
		civ3::direct_at<civ3::engine::sprite_draw_tinted>(c, depth, entry.sprite(), surface, u32(side_x(odd())), u32(side_y(odd())), float_bits(out), civ3::Palette(c, 0), 0);
		const uint8_t g = level(times(left_ms, grey_per_ms));
		if (g > darkest) {
			colour(grey(g));
			lines(entry, true);
		}
		const CreditsEntry next = CreditsEntry(c, entry.next().get());
		if (!next) return;
		civ3::direct_at<civ3::engine::sprite_draw_tinted>(c, depth, next.sprite(), surface, u32(side_x(!odd())), u32(side_y(!odd())), float_bits(times(t - entry_time, per_ms)), civ3::Palette(c, 0), 0);
		const uint8_t g2 = level((opaque - out) * grey_per_share);
		if (g2 <= darkest) return;
		colour(grey(g2));
		lines(*entry.next(), false);
		return;
	}
	if (self.stage() == scroll_start) {
		civ3::direct_at<civ3::engine::sprite_draw>(c, depth, self.sprite_1498(), surface, 0, 0, civ3::Palette(c, 0));
		self.stage() = scroll;
		self.started() = now();
		self.scrolled() = first_scrolled;
		return;
	}
	if (first < self.count()) {
		for (const auto& [k, v] : {std::pair{0u, clip_left}, std::pair{1u, 0}, std::pair{2u, clip_right}, std::pair{3u, screen_h}})
			civ3::bytes_of(clip).at<int32_t>(4 * k) = v;
		civ3::direct_at<civ3::engine::surface_set_clip>(c, depth, surface, clip);
		for (int32_t line = first; y < screen_h; ++line) {
			if (line >= self.count() || line < 0) break;
			const auto text = [&] { return self.stack()[u32(line)].get(); };
			const auto is = [&](const char* s) { return Bytes(c, text()).str() == s; };
			if (Bytes(c, text()).at<uint8_t>(0).get() && !is("$bink") && !is("$mss") && text())
				civ3::direct_at<civ3::engine::surface_draw_text_centered>(c, depth, surface, text(), 0, u32(y), u32(screen_w), u32(static_cast<int32_t>(Bytes(c, text()).str().size())));
			if (Bytes(c, text()).at<uint8_t>(0).get() && is("$bink"))
				civ3::direct_at<civ3::engine::sprite_draw_direct>(c, depth, sprite(bink_logo), surface, u32(centred_x(sprite(bink_logo))), u32(y), civ3::Palette(c, 0));
			if (Bytes(c, text()).at<uint8_t>(0).get() && is("$mss"))
				civ3::direct_at<civ3::engine::sprite_draw>(c, depth, sprite(mss_logo), surface, u32(centred_x(sprite(mss_logo))), u32(y), civ3::Palette(c, 0));
			y += self.line_height();
		}
		if (const JglSurface jgl = *surface.jgl_surface()) jgl.reset_clip_at(c, depth);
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
	if (civ3::direct_at<civ3::engine::window_shown>(c, depth, self.button_59c().as<civ3::Window>())) self.button_59c().as<::civ3::Window>().close_at(c, depth);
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
	direct_at<engine::form_clear>(c, depth, self.form(), black);
	civ3::direct_at<civ3::engine::sprite_draw_tinted>(c, depth, self.sprite_1498(), surface, 0, 0, std::bit_cast<uint32_t>(self.alpha().get()), civ3::Palette(c, 0), 0);
	self.alpha() = static_cast<float>(static_cast<double>(self.alpha().get()) - fade_step);
	self.step_time() = now();
}

void credits_paint(rc::Cpu& c, Credits self) {
	if (!self.stage()) return;
	const int32_t h = static_cast<int32_t>(civ3::direct_at<civ3::engine::surface_line_height>(c, 4, self.form().surface()));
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
		civ3::direct<civ3::engine::pump_mouse>(c);
		civ3::direct<civ3::engine::pump_keyboard>(c);
		civ3::direct<civ3::engine::flush_paint_messages>(c);
	};
	direct<credits_set_up>(c, self);
	civ3::direct<civ3::engine::window_show>(c, self.as<civ3::Window>());
	civ3::direct<civ3::game::play_sound_effect>(c, whoosh);
	self.done() = 0;
	direct<credits_load>(c, self);
	self.stage() = 0;
	self.alpha() = 1.0f;
	direct<window_open>(c, self.form().window(), 0u);
	self.button_59c().as<::civ3::Window>().open_at(c, 0, 0);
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
			self.as<::civ3::Window>().refresh_at(c, 0);
			drain();
		} else {
			// The only change from the original, which spins on the clock
			// here (0x004f8a96, 0x004f8ac4) until the test holds.
			platform_at<platform::timer::wait_until>(c, 0, spins::Proven::credits_run_tick, self.ticked() + tick_ms + 1);
		}
	}
	civ3::direct<civ3::game::play_sound_effect>(c, whoosh);
	self.as<::civ3::Window>().close_at(c, 0);
	civ3::direct_at<civ3::engine::form_reset>(c, 0, self.as<civ3::Form>());
	civ3::direct<civ3::engine::window_show>(c, civ3::the_main_screen(c).as<civ3::Window>());
	while (platform_at<platform::input::show_cursor>(c, 0, true) < 0) {
	}
}

void credits_entry_destruct(rc::Cpu& c, CreditsEntry entry) {
	const Sprite sprite = entry.sprite();
	sprite.vtable() = CIV3_VTABLE(sprite_vtable);
	direct<engine::sprite_release>(c, sprite);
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
uint32_t civ3::ui::credits_destruct(rc::Cpu& c, const civ3::Credits self) {
	self.form().window().vtable() = CIV3_VTABLE(credits_vtable);
	self.form().surface().vtable() = CIV3_VTABLE(credits_part_vtable);
	civ3::direct<civ3::engine::form_reset>(c, self.as<civ3::Form>());
	civ3::direct<civ3::engine::timer_destruct>(c, civ3::cast<civ3::EngineTimer>(c, self.timer()));
	civ3::ui::destruct_popup_button<civ3::ui::Inline::once>(c, 0, self.button_1cf4());
	civ3::direct<civ3::engine::surface_destruct>(c, self.surface_1a3c());
	civ3::direct<civ3::engine::form_destruct>(c, self.form_14c4());
	self.sprite_1498().vtable() = CIV3_VTABLE(sprite_vtable);
	civ3::direct<civ3::engine::sprite_release>(c, self.sprite_1498());
	civ3::ui::destruct_popup_button<civ3::ui::Inline::once>(c, 0, self.button_59c());
	return civ3::direct<civ3::engine::form_destruct>(c, self.as<civ3::Form>());
}
CIV3_ADAPTER(credits_destruct, civ3::ui::credits_destruct);

// Its scalar deleting destructor, slot 0 of its vtable, and the same from its
// surface's (slot 0xc), which `this` 0x274 into the form is.
civ3::Credits civ3::ui::credits_delete(rc::Cpu& c, civ3::Credits self, uint32_t flags) {
	civ3::direct<civ3::ui::credits_destruct>(c, self);
	if (flags & 1) civ3::direct<civ3::crt::operator_delete>(c, self.ptr());
	return self;
}
civ3::Credits civ3::ui::credits_delete_from_surface(rc::Cpu& c, civ3::Surface surface, uint32_t flags) {
	return civ3::direct<civ3::ui::credits_delete>(c, civ3::Form::from_surface(surface).as<civ3::Credits>(), flags);
}
CIV3_ADAPTER(credits_delete, civ3::ui::credits_delete);
CIV3_ADAPTER(credits_delete_from_surface, civ3::ui::credits_delete_from_surface);
