// The Historical Ranking (civ3/include/civ3/ui/end_screens.h).
//
// The screen player's rank is its score's bulbs, floor(score * 0.004),
// held to 13 (and in the result's phase to 0 and up): bulb n lights the
// title labels::rank_titles + 4n ("the Worthless" up). The draws keep the
// original's x87 sequence: floats multiplied as fild and fmul do, floor
// (0x0064bf08) as the host's with the condition codes of its own compare
// of the result with its argument, which its callers' later compares
// overwrite or leave, and _ftol.

#include "civ3/ui/state.h"
#include "civ3/ui/ui_styles.h"
#include "civ3/engine/state.h"
#include "civ3/ui/image_strings.h"
#include "civ3/engine/files.h"
#include "civ3/ui/main_screen.h"
#include "civ3/source_literals.h"
#include "platform/timer.h"
#include "platform/window.h"
#include "civ3/crt/format.h"
#include "civ3/crt/runtime.h"
#include "civ3/engine/animation.h"
#include "civ3/engine/audio.h"
#include "civ3/engine/drawing.h"
#include "civ3/engine/startup.h"
#include "civ3/engine/flc.h"
#include "civ3/engine/window.h"
#include "civ3/engine/sprites.h"
#include "civ3/engine/text.h"
#include "civ3/game/audio.h"
#include "civ3/guest/bytes.h"
#include "civ3/ui/art_assets.h"
#include "civ3/ui/front_end.h"
#include "civ3/engine/pcx.h"
#include "civ3/game/labels.h"
#include "civ3/game/paths.h"
#include "civ3/game/player.h"
#include "civ3/game/scenario.h"
#include "civ3/guest/override.h"
#include "civ3/ui/end_screens.h"
#include "civ3/game/state.h"

#include <cmath>
#include <bit>
#include <optional>

namespace civ3::image_strings {
namespace {

CIV3_GLOBAL_INIT(rank_view_art, rank_view_art, gaddr<const char>[20], {
	str_rank_view_art_0.ptr(),
	str_rank_view_art_1.ptr(),
	str_rank_view_art_2.ptr(),
	str_rank_view_art_3.ptr(),
	str_rank_view_art_4.ptr(),
	str_rank_view_art_5.ptr(),
	str_rank_view_art_6.ptr(),
	str_rank_view_art_7.ptr(),
	str_rank_view_art_8.ptr(),
	str_rank_view_art_9.ptr(),
	str_rank_view_art_10.ptr(),
	str_rank_view_art_11.ptr(),
	str_rank_view_art_12.ptr(),
	str_rank_view_art_13.ptr(),
	str_rank_view_art_14.ptr(),
	str_rank_view_art_15.ptr(),
	str_rank_view_art_16.ptr(),
	str_rank_view_art_17.ptr(),
	str_rank_view_art_18.ptr(),
	str_rank_view_art_19.ptr()
});

} // namespace
} // namespace civ3::image_strings

namespace civ3::ui {

namespace {

// The art's names, in the order of their table (rank_view_art): the
// background, the banner, the 14 bulbs and the four FLCs.
constexpr uint32_t background_art = 0, banner_art = 1, bulb_art = 2, flc_art = 16;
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

// The background and the bulbs pass a null drawing surface for a null form.
Surface surface_or_null(RankView self) { return self ? self.form().surface() : Surface::none(); }

gaddr<const char> label_text(uint32_t offset) {
	const gaddr<const char> label = civ3::text_labels()[offset / sizeof(uint32_t)].get();
	return engine::text_buffer_check_ptr(the_text_buffer(), label).as<const char>();
}
uint32_t frames_of(const Flc& flc) { return flc.data() ? flc.header()->frames_per_direction() : 0u; }

// floor (0x0064bf08) as its caller sees it: its result, and the condition
// codes of its compare of the result with its argument (0x0064bf99).
// The screen player's score's bulbs, before floor.
double score_bulbs() {
	const Player p = player(civ3::the_main_screen().screen_player());
	return static_cast<double>(p.score().get()) * static_cast<double>(bulbs_a_point);
}
double bulbs_held() {
	const double f = std::floor(score_bulbs());
	return f < most_lit ? f : most_lit;
}

uint32_t divide(uint32_t a, uint32_t b, const char* fn) {
	if (!b) divide_error(fn);
	return a / b;
}

// A bulb's sound, pitched by its count of cents.
void sound_bulb(int32_t pitch_n, float per) {
	const int32_t pitch = civ3::ftol(static_cast<double>(pitch_n) * static_cast<double>(per));
	engine::sound_set_pitch(interface_sounds()[bulb_sound], static_cast<uint32_t>(pitch));
	game::play_sound_effect(bulb_sound);
}

// The label beside bulb row `row`: "<the leader's name> <its title>",
// centred in the column.
void draw_title(RankView self, uint32_t title_at, int32_t y) {
	civ3::temp_str().bytes()[0] = 0;
	const gaddr<const char> title = label_text(title_at);
	const Player p = player(civ3::the_main_screen().screen_player());
	const gaddr<char> name = players::leader_name(p);
	crt::format(civ3::temp_str().ptr(), ::civ3::source_literals::str_two_texts.ptr(), crt::string_arg(name), crt::string_arg(title));
	const Bytes text = civ3::bytes_of(temp_str());
	const int32_t length = static_cast<int32_t>(text.str().size());
	engine::surface_draw_text_centered(self.form().surface(), text.ptr<const char>(), static_cast<uint32_t>(column_x), static_cast<uint32_t>(y), static_cast<uint32_t>(column_width), length);
}

void draw_at(Sprite sprite, Surface surface, int32_t x, int32_t y) {
	engine::sprite_draw(sprite, surface, static_cast<uint32_t>(x), static_cast<uint32_t>(y), Palette::none());
}
void draw_tinted(Sprite sprite, Surface surface, int32_t x, int32_t y, float tint) {
	engine::sprite_draw_tinted(sprite, surface, static_cast<uint32_t>(x), static_cast<uint32_t>(y), std::bit_cast<uint32_t>(tint), Palette::none(), 0);
}
// The warrior's frame of FLC player `k`, decoded and drawn.
void draw_warrior(RankView self, uint32_t k, int32_t frame) {
	const Sprite sprite = engine::flc_player_decode(self.players()[k], 0, static_cast<uint32_t>(frame), Sprite::none());
	draw_at(sprite, self.form().surface(), warrior_x, warrior_y);
}

// What the three phases share: the heading's font and line, whose bottom
// the bulbs' rows are counted from; the rows' font; the banner's column.
struct Rows {
	int32_t top;     // the heading's bottom, surface_draw_text_fit's
	int32_t height;  // a row's: the banner's
	int32_t text_dy; // the title's line in its row
	int32_t banner_x;
};
Rows lay_out(RankView self) {
	const Surface surface = self.form().surface();
	Rows r{};
	r.top = static_cast<int32_t>(engine::surface_draw_text_fit(surface, label_text(labels::rank_view_heading), column_x, heading_y, column_width));
	r.height = self.banners()[0].height();
	const DrawingFont font = civ3::ui::font_get(static_cast<int32_t>(rank_font), 0);
	r.text_dy = (r.height - font.baseline_height()) / 2;
	return r;
}
int32_t banner_x(RankView self) { return (column_width - self.banners()[0].width()) / 2 + column_x; }
void set_font(RankView self, uint32_t size) {
	const DrawingFont font = font_get(static_cast<int32_t>(size), 0), fallback(0);
	engine::surface_set_font(self.form().surface(), font, fallback, fallback, fallback);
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
	return reading + static_cast<uint32_t>((blink <= blink_on ? blink_on + 1 : blink_cycle) - blink);
}

} // namespace

void rank_view_set_up(RankView self) {

	civ3::storage_t<Surface> surface_storage{};
	const Surface surface = civ3::local_view<Surface>(surface_storage);
	civ3::storage_t<UiRect> rect_storage{};
	const UiRect rect = civ3::local_view<UiRect>(rect_storage);
	engine::surface_construct(surface);
	const int32_t sw = civ3::the_scenario().screen_width(), sh = civ3::the_scenario().screen_height();
	engine::surface_init(surface, static_cast<uint32_t>(sw), static_cast<uint32_t>(sh), 0, 1, 0, 0);
	const auto read = [&](gaddr<const char> name) {
		const gaddr<char> path = paths::scenario_resolve(the_scenario(), name, true);
		engine::pcx_read(surface, path, civ3::Palette::none(), 0, 0x100, 1);
	};
	// The read picture's size, its height asked first.
	const auto size = [&](uint32_t& w, uint32_t& h) {
		w = h = 0;
		if (!surface.jgl_surface()) return;
		h = drawing_surface(surface).height();
		if (surface.jgl_surface()) w = drawing_surface(surface).width();
	};
	const auto copy = [&](Sprite sprite, int32_t x, int32_t y, int32_t w, int32_t h) {
		engine::sprite_copy_surface(sprite, surface, x, y, w, h, 1, 1);
	};
	const auto art = image_strings::rank_view_art();
	uint32_t w, h;
	read(art[background_art].get());
	size(w, h);
	copy(self.background(), 0, 0, w, h);
	const int32_t left = (sw - self.background().width()) / 2, top = (sh - self.background().height()) / 2;
	size(w, h);
	rect.left() = left;
	rect.top() = top;
	rect.right() = left + static_cast<int32_t>(w);
	rect.bottom() = top + static_cast<int32_t>(h);
	if (!engine::window_set_rect(self.form(), rect, nullptr, 0u, Window::none(), Window::none(), engine::WindowFrameMetrics::none())) {
		read(art[banner_art].get());
		for (int32_t k = 0, y = 1; y < 1 + 2 * banner_step; ++k, y += banner_step)
			copy(self.banners()[k], 1, y, banner_width, banner_height);
		for (uint32_t k = 0; k < RankView::bulb_count; ++k) {
			read(art[bulb_art + k].get());
			size(w, h);
			copy(self.bulbs()[k], 0, 0, w, h);
		}
		engine::surface_release(surface);
		for (uint32_t k = 0; k < 4; ++k) {
			const Flc flc = self.flcs()[k];
			const gaddr<char> path =
			    paths::scenario_resolve(the_scenario(), art[flc_art + k].get(), true);
			engine::flc_open(flc, path, flc.load_flags(), civ3::Palette::none(), 1);
			engine::flc_player_attach(self.players()[k], flc, 0);
		}
		self.closed() = 0;
		self.phase_done() = 0;
	}
	engine::surface_destruct(surface);
}

void rank_view_show(RankView self) {
	const uint64_t invocation = platform::window::begin_round_loop();
	rank_view_set_up(self);
	engine::window_show(self.form().window());
	self.bulb_sounded() = -1;
	self.phase() = 0;
	self.phase_started() = platform::timer::milliseconds();
	self.victory_sounded() = 0;
	self.smash_sounded() = 0;
	self.result_sounded() = 0;
	window_open(self.as<Window>(), 0u);
	// Each phase until its draw or the input ends it, all until Escape
	// does.
	if (!self.closed()) {
		while (self.phase() < 3) {
			self.phase_done() = 0;
			self.phase_started() = platform::timer::milliseconds();
			while (!self.phase_done() && !self.closed()) {
				self.as<::civ3::Window>().refresh();
				self.as<::civ3::Window>().present();
				engine::pump_mouse();
				engine::pump_keyboard();
				// The only change from the original, which goes round again at
				// once here (0x005896b1): the round waited out where it repeats.
				platform::window::frame_wait(rounds::Proven::rank_view_show_round, invocation, [self](uint32_t t) { return blink_still(self, t); });
			}
			self.phase() += 1;
			if (self.closed()) break;
		}
	}
	engine::window_show(the_main_screen().as<Window>());
	engine::sprite_release(self.background());
	for (uint32_t k = 0; k < 2; ++k) engine::sprite_release(self.banners()[k]);
	for (uint32_t k = 0; k < RankView::bulb_count; ++k) engine::sprite_release(self.bulbs()[k]);
	for (uint32_t k = 0; k < 4; ++k) {
		engine::flc_close(self.flcs()[k]);
		engine::flc_player_release(self.players()[k]);
	}
	engine::form_reset(self.form());
}

void rank_view_draw(RankView self) {
	const Surface surface = self.form().surface();
	draw_at(self.background(), surface_or_null(self), 0, 0);
	const gaddr<const char> title = label_text(labels::rank_view_title);
	const DrawingFont font = font_get(static_cast<int32_t>(title_font), 0);
	if (title) {
		const int32_t length = static_cast<int32_t>(Bytes(title).str().size());
		engine::surface_draw_text_centered_at_with_font(surface, font, title, static_cast<uint32_t>(title_x), static_cast<uint32_t>(title_y), length);
	}
	const int32_t elapsed = static_cast<int32_t>(platform::timer::milliseconds() - self.phase_started());
	switch (self.phase()) {
	case 0: rank_view_draw_wait(self, elapsed); break;
	case 1: rank_view_draw_smash(self, elapsed); break;
	case 2: rank_view_draw_result(self, elapsed); break;
	default: break;
	}
	draw_at(art_assets::exit_box_sprite(), surface, close_x, close_y);
	const Sprite box = close_button_sprites()[self.hovered() == RankView::close_box ? 1 : 0];
	draw_at(box, surface, close_x + 0x1d, close_y + 0xf);
}

void rank_view_draw_wait(RankView self, int32_t elapsed) {
	// The bulb the cycle is at: up the first half, down the second.
	const int32_t k = civ3::ftol(std::floor(static_cast<double>(elapsed % wait_cycle) * static_cast<double>(wait_bulbs_a_ms)));
	set_font(self, heading_font);
	const Surface surface = self.form().surface();
	engine::surface_draw_text_fit(surface, label_text(labels::rank_view_heading), column_x, heading_y, column_width);
	const Surface drawn_on = surface_or_null(self);
	if (k < RankView::bulb_count - 1) {
		draw_tinted(self.bulbs()[k], drawn_on, bulbs_x, 0, half_tint);
		draw_at(self.bulbs()[k + 1], drawn_on, bulbs_x, 0);
		if (k + 1 != self.bulb_sounded()) {
			sound_bulb((k + 1) * 1200, thirteenth);
			self.bulb_sounded() = k + 1;
		}
	} else {
		const int32_t down = 2 * (RankView::bulb_count - 1) - 1 - k;
		draw_tinted(self.bulbs()[down + 1], drawn_on, bulbs_x, 0, half_tint);
		draw_at(self.bulbs()[down], drawn_on, bulbs_x, 0);
		// Kept negative (-1 less the bulb) while the cycle comes down.
		if (down != -1 - self.bulb_sounded()) {
			sound_bulb(down * 1000, fourteenth);
			self.bulb_sounded() = -1 - down;
		}
	}
	draw_at(self.banners()[0], surface, banner_x(self), banner_floor - self.banners()[0].height());
	draw_warrior(self, RankView::smash, 0);
	if (elapsed > wait_end) self.phase_done() = 1;
}

void rank_view_draw_smash(RankView self, int32_t elapsed) {
	const int32_t lit = civ3::ftol(bulbs_held());
	// The ms that each of the strike's frames shows.
	const uint32_t frame_ms = divide(smash_length, frames_of(self.flcs()[RankView::smash]) - 1, "rank_view_draw_smash");
	set_font(self, heading_font);
	const Rows r = lay_out(self);
	const int32_t floor_y = banner_floor - r.height;
	const int32_t raised_y = (RankView::bulb_count - lit) * r.height + r.top;
	const int32_t bx = banner_x(self);
	int32_t frame = 0;
	set_font(self, rank_font);
	const Surface surface = self.form().surface();
	const auto titles = [&](int32_t count) {
		int32_t row = RankView::bulb_count;
		for (int32_t k = 0; k < count; ++k, --row) {
			draw_at(self.bulbs()[k], surface, bulbs_x, 0);
			draw_title(self, labels::rank_titles + 4 * static_cast<uint32_t>(k), self.banners()[0].height() * row + r.text_dy + r.top);
		}
	};
	if (elapsed < smash_start) {
		self.bulb_sounded() = -1;
		draw_at(self.banners()[0], surface, bx, floor_y);
	} else if (elapsed - smash_start < smash_length) {
		const int32_t since = elapsed - smash_start;
		if (!frame_ms) divide_error("rank_view_draw_smash");
		frame = since / static_cast<int32_t>(frame_ms);
		// The light's rise once the strike's 13th frame is on: a quarter of
		// a sine over the frames left.
		const int32_t rise_start = static_cast<int32_t>(frame_ms * 13u);
		const double angle = (static_cast<double>(since - rise_start) * static_cast<double>(quarter_turn)) /
		                     static_cast<double>(smash_length - rise_start);
		double rise = std::sin(angle);
		int32_t at;
		if (frame < 13) {
			rise = 0.0;
			at = civ3::ftol(-1.0);
		} else {
			at = civ3::ftol(std::floor(static_cast<double>(lit) * rise + half));
		}
		if (at > 0) titles(at);
		if (at != -1) {
			if (at != self.bulb_sounded()) {
				sound_bulb(at * 1000, fourteenth);
				self.bulb_sounded() = at;
			}
			draw_at(self.bulbs()[at], surface, bulbs_x, 0);
		}
		int32_t y;
		if (frame < 13) {
			y = civ3::ftol(static_cast<double>(floor_y));
		} else {
			const double up = static_cast<double>(raised_y - floor_y) * rise + static_cast<double>(floor_y);
			y = civ3::ftol(std::floor(up) - one);
		}
		draw_at(self.banners()[1], surface, bx, y);
		if (y == raised_y) draw_title(self, labels::rank_titles + 4 * static_cast<uint32_t>(at), r.text_dy + y);
	} else {
		frame = static_cast<int32_t>(frames_of(self.flcs()[RankView::smash])) - 1;
		draw_at(self.banners()[1], surface, bx, raised_y);
		if (lit >= 0) titles(lit + 1);
		if (lit != self.bulb_sounded()) {
			sound_bulb(lit * 1000, fourteenth);
			self.bulb_sounded() = lit;
		}
		self.phase_done() = 1;
	}
	draw_warrior(self, RankView::smash, frame);
	if (!self.smash_sounded()) {
		self.smash_sounded() = 1;
		game::play_sound_effect(smash_sound);
	}
}

void rank_view_draw_result(RankView self, int32_t elapsed) {
	set_font(self, heading_font);
	// The bulbs, from none to most_lit: none where fewer than most_lit are none or fewer.
	const double f = std::floor(score_bulbs());
	const bool none = f < most_lit && !(f > 0.0);
	const int32_t lit = civ3::ftol(none ? 0.0 : bulbs_held());
	const Rows r = lay_out(self);
	set_font(self, rank_font);
	const Surface surface = self.form().surface();
	for (int32_t k = 0, row = RankView::bulb_count; k < lit; ++k, --row) {
		draw_title(self, labels::rank_titles + 4 * static_cast<uint32_t>(k), self.banners()[0].height() * row + r.text_dy + r.top);
		draw_at(self.bulbs()[k], surface, bulbs_x, 0);
	}
	const int32_t blink = elapsed % blink_cycle;
	const int32_t bx = banner_x(self);
	const int32_t row = RankView::bulb_count - lit;
	if (blink > blink_on) {
		if (lit != self.bulb_sounded()) {
			sound_bulb(lit * 1000, fourteenth);
			self.bulb_sounded() = lit;
		}
		draw_at(self.bulbs()[lit], surface, bulbs_x, 0);
		draw_at(self.banners()[1], surface, bx, self.banners()[0].height() * row + r.top);
	} else {
		self.bulb_sounded() = -1;
		draw_at(self.banners()[0], surface, bx, self.banners()[0].height() * row + r.top);
		if (blink < blink_fade) {
			const float tint = static_cast<float>(one - static_cast<double>(blink) * static_cast<double>(fade_a_ms));
			draw_tinted(self.bulbs()[lit], surface, bulbs_x, 0, tint);
			draw_tinted(self.banners()[1], surface, bx, self.banners()[0].height() * row + r.top, tint);
		}
	}
	draw_title(self, labels::rank_titles + 4 * static_cast<uint32_t>(lit), self.banners()[0].height() * row + r.text_dy + r.top);
	// The warrior's FLC by the rank: its last frame once the strike's time
	// is over, -1 where it has none. The fall's frames are counted with the
	// scratch's (0x0058a578).
	const auto frame_of = [&](uint32_t shown, uint32_t counted) {
		if (elapsed >= smash_length) {
			const Flc flc = self.flcs()[shown];
			return flc.data() ? static_cast<int32_t>(frames_of(flc)) - 1 : -1;
		}
		const uint32_t frame_ms = divide(smash_length, frames_of(self.flcs()[counted]), "rank_view_draw_result");
		return static_cast<int32_t>(divide(static_cast<uint32_t>(elapsed), frame_ms, "rank_view_draw_result"));
	};
	if (lit < falls_below) {
		draw_warrior(self, RankView::death, frame_of(RankView::death, RankView::scratch));
		if (!self.result_sounded()) {
			self.result_sounded() = 1;
			game::play_sound_effect(death_sound);
		}
	} else if (lit >= cheers_from) {
		draw_warrior(self, RankView::victory, frame_of(RankView::victory, RankView::victory));
		if (!self.victory_sounded()) {
			self.victory_sounded() = 1;
			game::play_sound_effect(victory_sound);
		}
	} else {
		draw_warrior(self, RankView::scratch, frame_of(RankView::scratch, RankView::scratch));
		if (!self.result_sounded()) {
			self.result_sounded() = 1;
			game::play_sound_effect(scratch_sound);
		}
	}
}

namespace {

bool in_close_box(int32_t x, int32_t y) {
	const Sprite box = art_assets::exit_box_sprite();
	return x >= close_x && x < box.width() + close_x && y >= close_y && y < box.height() + close_y;
}

} // namespace

void rank_view_mouse_move(RankView self, int32_t x, int32_t y) {
	if (!in_close_box(x, y)) {
		self.hovered() = -1;
		return;
	}
	if (self.hovered() != RankView::close_box && engine::feedback_on())
		engine::feedback_play(::civ3::source_literals::str_mouseoverleft.ptr());
	self.hovered() = RankView::close_box;
}

void rank_view_click(RankView self, int32_t x, int32_t y) {
	self.hovered() = in_close_box(x, y) ? RankView::close_box : -1;
	self.phase_done() = self.hovered() == RankView::close_box;
}

uint32_t rank_view_key_down(RankView self, uint32_t, uint32_t key) {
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

void rank_view_destruct(RankView self) {
	crt::eh_vector_destructor_iterator(self.players()[0].ptr(), uint32_t{sizeof(FlcPlayerLayout)}, 4, code_of<&engine::flc_player_destruct>());
	crt::eh_vector_destructor_iterator(self.flcs()[0].ptr(), uint32_t{sizeof(FlcLayout)}, 4, code_of<&engine::flc_destruct>());
	crt::eh_vector_destructor_iterator(self.bulbs()[0].ptr(), Sprite::size, RankView::bulb_count, code_of<&engine::sprite_destruct>());
	crt::eh_vector_destructor_iterator(self.banners()[0].ptr(), Sprite::size, 2, code_of<&engine::sprite_destruct>());
	self.background().vtable() = CIV3_VTABLE(sprite_vtable);
	engine::sprite_release(self.background());
	engine::form_destruct(self.form());
}

// Slot 0 deletes the full object. The surface part's slot 3 adjusts this.
gaddr<RankView> rank_view_delete(RankView self, uint32_t flags) {
	rank_view_destruct(self);
	if (flags & 1) crt::operator_delete(self.ptr());
	return self.ptr();
}

gaddr<RankView> rank_view_part_delete(Surface part, uint32_t flags) {
	return rank_view_delete(Form::from_surface(part).as<RankView>(), flags);
}

} // namespace civ3::ui

