// The Historical Ranking (civ3/include/civ3/ui/end_screens.h).
//
// The screen player's rank is its score's bulbs, floor(score * 0.004),
// held to 13 (and in the result's phase to 0 and up): bulb n lights the
// title labels::rank_titles + 4n ("the Worthless" up). The draws keep the
// original's x87 sequence: floats multiplied as fild and fmul do, floor
// (0x0064bf08) as the host's with the condition codes of its own compare
// of the result with its argument, which its callers' later compares
// overwrite or leave, and _ftol.

#include "civ3/ui/native/ui_styles.h"
#include "civ3/ui/image_strings.h"
#include "civ3/engine/files.h"
#include "civ3/ui/main_screen.h"
#include "civ3/source_literals.h"
#include "platform/timer.h"
#include "platform/window.h"
#include "civ3/crt/format.h"
#include "civ3/crt/runtime.h"
#include "civ3/engine/native/animation_ends.h"
#include "civ3/engine/native/audio.h"
#include "civ3/engine/native/drawing.h"
#include "civ3/engine/native/feedback.h"
#include "civ3/engine/native/flc.h"
#include "civ3/engine/native/form.h"
#include "civ3/engine/native/message_pump.h"
#include "civ3/engine/native/sprites.h"
#include "civ3/engine/native/startup.h"
#include "civ3/engine/native/surface.h"
#include "civ3/engine/native/text_alignment.h"
#include "civ3/engine/native/text_fields.h"
#include "civ3/engine/native/text_flow.h"
#include "civ3/engine/native/window_create.h"
#include "civ3/game/audio.h"
#include "civ3/guest/bytes.h"
#include "civ3/ui/art_assets.h"
#include "civ3/ui/front_end.h"
#include "civ3/engine/drawing.h"
#include "civ3/engine/pcx.h"
#include "civ3/game/labels.h"
#include "civ3/game/paths.h"
#include "civ3/game/player.h"
#include "civ3/game/scenario.h"
#include "civ3/guest/override.h"
#include "civ3/ui/end_screens.h"

#include <cmath>
#include <bit>
#include <optional>

namespace civ3::ui {

namespace {

using rc::Cpu;

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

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

CIV3_GLOBAL(ranking_sounds, interface_sounds, embed<SoundProxy>[63]);

// The background and the bulbs pass a null drawing surface for a null form.
Surface surface_or_null(rc::Cpu& c, RankView self) { return self ? self.form().surface() : Surface::none(c); }

gaddr<const char> label_text(Cpu& c, uint32_t offset) {
	const gaddr<const char> label = civ3::text_labels(c)[offset / sizeof(uint32_t)].get();
	return direct<engine::text_buffer_check_ptr>(c, the_text_buffer(c), label).as<const char>();
}
uint32_t frames_of(const Flc& flc) { return flc.data() ? flc.header()->frames_per_direction() : 0u; }

// floor (0x0064bf08) as its caller sees it: its result, and the condition
// codes of its compare of the result with its argument (0x0064bf99).
// The screen player's score's bulbs, before floor.
double score_bulbs(Cpu& c) {
	const Player p = player(c, u32(civ3::the_main_screen(c).screen_player()));
	return static_cast<double>(p.score().get()) * static_cast<double>(bulbs_a_point);
}
double bulbs_held(Cpu& c) {
	const double f = std::floor(score_bulbs(c));
	return f < most_lit ? f : most_lit;
}

uint32_t divide(Cpu& c, uint32_t a, uint32_t b, const char* fn) {
	if (!b) divide_error(c, fn);
	return a / b;
}

// A bulb's sound, pitched by its count of cents.
void sound_bulb(Cpu& c, int32_t pitch_n, float per) {
	const int32_t pitch = civ3::ftol(static_cast<double>(pitch_n) * static_cast<double>(per));
	direct<engine::sound_set_pitch>(c, ranking_sounds(c)[bulb_sound], u32(pitch));
	direct<game::play_sound_effect>(c, bulb_sound);
}

// The label beside bulb row `row`: "<the leader's name> <its title>",
// centred in the column.
void draw_title(Cpu& c, RankView self, uint32_t title_at, int32_t y) {
	civ3::temp_str(c).bytes()[0] = 0;
	const gaddr<const char> title = label_text(c, title_at);
	const Player p = player(c, u32(civ3::the_main_screen(c).screen_player()));
	const gaddr<char> name = direct<players::leader_name>(c, p);
	crt::format(c, civ3::temp_str(c).ptr(), ::civ3::source_literals::str_two_texts.ptr(), crt::string_arg(c, name), crt::string_arg(c, title));
	const Bytes text = civ3::bytes_of(temp_str(c));
	const int32_t length = static_cast<int32_t>(text.str().size());
	direct<engine::surface_draw_text_centered>(c, self.form().surface(), text.ptr<const char>(),
		u32(column_x), u32(y), u32(column_width), length);
}

void draw_at(Cpu& c, Sprite sprite, Surface surface, int32_t x, int32_t y) {
	direct<engine::sprite_draw>(c, sprite, surface, u32(x), u32(y), Palette::none(c));
}
void draw_tinted(Cpu& c, Sprite sprite, Surface surface, int32_t x, int32_t y, float tint) {
	direct<engine::sprite_draw_tinted>(c, sprite, surface, u32(x), u32(y), std::bit_cast<uint32_t>(tint), Palette::none(c), 0);
}
// The warrior's frame of FLC player `k`, decoded and drawn.
void draw_warrior(Cpu& c, RankView self, uint32_t k, int32_t frame) {
	const Sprite sprite = direct<engine::flc_player_decode>(c, self.players()[k], 0, u32(frame), Sprite::none(c));
	draw_at(c, sprite, self.form().surface(), warrior_x, warrior_y);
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
	const Surface surface = self.form().surface();
	Rows r{};
	r.top = static_cast<int32_t>(direct<engine::surface_draw_text_fit>(c, surface,
		label_text(c, labels::rank_view_heading), column_x, heading_y, column_width));
	r.height = self.banners()[0].height();
	const DrawingFont font = civ3::ui::font_get_at(c, 0, static_cast<int32_t>(rank_font), 0, 0);
	r.text_dy = (r.height - font.baseline_height()) / 2;
	return r;
}
int32_t banner_x(RankView self) { return (column_width - self.banners()[0].width()) / 2 + column_x; }
void set_font(Cpu& c, RankView self, uint32_t size) {
	const DrawingFont font = font_get_at(c, 0, static_cast<int32_t>(size), 0, 0), fallback(c, 0);
	direct<engine::surface_set_font>(c, self.form().surface(), font, fallback, fallback, fallback);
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

	civ3::storage_t<Surface> surface_storage{};
	const Surface surface = civ3::local_view<Surface>(surface_storage);
	civ3::storage_t<UiRect> rect_storage{};
	const UiRect rect = civ3::local_view<UiRect>(rect_storage);
	direct_at<engine::surface_construct>(c, depth, surface);
	const int32_t sw = civ3::the_scenario(c).screen_width(), sh = civ3::the_scenario(c).screen_height();
	direct_at<engine::surface_init>(c, depth, surface, u32(sw), u32(sh), 0, 1, 0, 0);
	const auto read = [&](gaddr<const char> name) {
		const gaddr<char> path = direct_at<paths::scenario_resolve>(c, depth, the_scenario(c), name, true);
		direct_at<engine::pcx_read>(c, depth, surface, path, civ3::Palette::none(c), 0, 0x100, 1);
	};
	// The read picture's size, its height asked first.
	const auto size = [&](uint32_t& w, uint32_t& h) {
		w = h = 0;
		if (!surface.jgl_surface()) return;
		h = drawing_surface(c, surface).height_at(c, depth);
		if (surface.jgl_surface()) w = drawing_surface(c, surface).width_at(c, depth);
	};
	const auto copy = [&](Sprite sprite, int32_t x, int32_t y, int32_t w, int32_t h) {
		direct_at<engine::sprite_copy_surface>(c, depth, sprite, surface, x, y, w, h, 1, 1);
	};
	const auto art = image_strings::rank_view_art(c);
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
	if (!direct_at<engine::window_set_rect>(c, depth, self.form(), rect, nullptr, 0u, Window::none(c), Window::none(c),
		engine::WindowFrameMetrics::none(c))) {
		read(art[banner_art].get());
		for (int32_t k = 0, y = 1; y < 1 + 2 * banner_step; ++k, y += banner_step)
			copy(self.banners()[u32(k)], 1, y, banner_width, banner_height);
		for (uint32_t k = 0; k < RankView::bulb_count; ++k) {
			read(art[bulb_art + k].get());
			size(w, h);
			copy(self.bulbs()[k], 0, 0, w, h);
		}
		direct_at<engine::surface_release>(c, depth, surface);
		for (uint32_t k = 0; k < 4; ++k) {
			const Flc flc = self.flcs()[k];
			const gaddr<char> path =
			    direct_at<paths::scenario_resolve>(c, depth, the_scenario(c), art[flc_art + k].get(), true);
			direct_at<engine::flc_open>(c, depth, flc, path, flc.load_flags(), civ3::Palette::none(c), 1);
			direct_at<engine::flc_player_attach>(c, depth, self.players()[k], flc, 0);
		}
		self.closed() = 0;
		self.phase_done() = 0;
	}
	direct_at<engine::surface_destruct>(c, depth, surface);
}

void rank_view_show(rc::Cpu& c, RankView self) {
	const uint64_t invocation = platform::window::begin_round_loop();
	direct<rank_view_set_up>(c, self);
	direct<engine::window_show>(c, self.form().window());
	self.bulb_sounded() = -1;
	self.phase() = 0;
	self.phase_started() = platform_at<platform::timer::milliseconds>(c, 0);
	self.victory_sounded() = 0;
	self.smash_sounded() = 0;
	self.result_sounded() = 0;
	direct<window_open>(c, self.as<Window>(), 0u);
	// Each phase until its draw or the input ends it, all until Escape
	// does.
	if (!self.closed()) {
		while (self.phase() < 3) {
			self.phase_done() = 0;
			self.phase_started() = platform_at<platform::timer::milliseconds>(c, 0);
			while (!self.phase_done() && !self.closed()) {
				self.as<::civ3::Window>().refresh(c);
				self.as<::civ3::Window>().present(c);
				direct<engine::pump_mouse>(c);
				direct<engine::pump_keyboard>(c);
				// The only change from the original, which goes round again at
				// once here (0x005896b1): the round waited out where it repeats.
				platform_at<platform::window::frame_wait>(c, 0, rounds::Proven::rank_view_show_round, invocation, [self](uint32_t t) { return blink_still(self, t); });
			}
			self.phase() += 1;
			if (self.closed()) break;
		}
	}
	direct<engine::window_show>(c, the_main_screen(c).as<Window>());
	direct<engine::sprite_release>(c, self.background());
	for (uint32_t k = 0; k < 2; ++k) direct<engine::sprite_release>(c, self.banners()[k]);
	for (uint32_t k = 0; k < RankView::bulb_count; ++k) direct<engine::sprite_release>(c, self.bulbs()[k]);
	for (uint32_t k = 0; k < 4; ++k) {
		direct<engine::flc_close>(c, self.flcs()[k]);
		direct<engine::flc_player_release>(c, self.players()[k]);
	}
	direct<engine::form_reset>(c, self.form());
}

void rank_view_draw(rc::Cpu& c, RankView self) {
	const Surface surface = self.form().surface();
	draw_at(c, self.background(), surface_or_null(c, self), 0, 0);
	const gaddr<const char> title = label_text(c, labels::rank_view_title);
	const DrawingFont font = font_get_at(c, 0, static_cast<int32_t>(title_font), 0, 0);
	if (title) {
		const int32_t length = static_cast<int32_t>(Bytes(c, title).str().size());
		direct<engine::surface_draw_text_centered_at_with_font>(c, surface, font, title, u32(title_x), u32(title_y), length);
	}
	const int32_t elapsed = static_cast<int32_t>(platform_at<platform::timer::milliseconds>(c, 0) - self.phase_started());
	switch (self.phase()) {
	case 0: direct<rank_view_draw_wait>(c, self, elapsed); break;
	case 1: direct<rank_view_draw_smash>(c, self, elapsed); break;
	case 2: direct<rank_view_draw_result>(c, self, elapsed); break;
	default: break;
	}
	draw_at(c, art_assets::exit_box_sprite(c), surface, close_x, close_y);
	const Sprite box = close_button_sprites(c)[self.hovered() == RankView::close_box ? 1 : 0];
	draw_at(c, box, surface, close_x + 0x1d, close_y + 0xf);
}

void rank_view_draw_wait(rc::Cpu& c, RankView self, int32_t elapsed) {
	// The bulb the cycle is at: up the first half, down the second.
	const int32_t k = civ3::ftol(std::floor(static_cast<double>(elapsed % wait_cycle) * static_cast<double>(wait_bulbs_a_ms)));
	set_font(c, self, heading_font);
	const Surface surface = self.form().surface();
	direct<engine::surface_draw_text_fit>(c, surface, label_text(c, labels::rank_view_heading), column_x, heading_y, column_width);
	const Surface drawn_on = surface_or_null(c, self);
	if (k < RankView::bulb_count - 1) {
		draw_tinted(c, self.bulbs()[u32(k)], drawn_on, bulbs_x, 0, half_tint);
		draw_at(c, self.bulbs()[u32(k + 1)], drawn_on, bulbs_x, 0);
		if (k + 1 != self.bulb_sounded()) {
			sound_bulb(c, (k + 1) * 1200, thirteenth);
			self.bulb_sounded() = k + 1;
		}
	} else {
		const int32_t down = 2 * (RankView::bulb_count - 1) - 1 - k;
		draw_tinted(c, self.bulbs()[u32(down + 1)], drawn_on, bulbs_x, 0, half_tint);
		draw_at(c, self.bulbs()[u32(down)], drawn_on, bulbs_x, 0);
		// Kept negative (-1 less the bulb) while the cycle comes down.
		if (down != -1 - self.bulb_sounded()) {
			sound_bulb(c, down * 1000, fourteenth);
			self.bulb_sounded() = -1 - down;
		}
	}
	draw_at(c, self.banners()[0], surface, banner_x(self), banner_floor - self.banners()[0].height());
	draw_warrior(c, self, RankView::smash, 0);
	if (elapsed > wait_end) self.phase_done() = 1;
}

void rank_view_draw_smash(rc::Cpu& c, RankView self, int32_t elapsed) {
	const int32_t lit = civ3::ftol(bulbs_held(c));
	// The ms that each of the strike's frames shows.
	const uint32_t frame_ms = divide(c, smash_length, frames_of(self.flcs()[RankView::smash]) - 1, "rank_view_draw_smash");
	set_font(c, self, heading_font);
	const Rows r = lay_out(c, self);
	const int32_t floor_y = banner_floor - r.height;
	const int32_t raised_y = (RankView::bulb_count - lit) * r.height + r.top;
	const int32_t bx = banner_x(self);
	int32_t frame = 0;
	set_font(c, self, rank_font);
	const Surface surface = self.form().surface();
	const auto titles = [&](int32_t count) {
		int32_t row = RankView::bulb_count;
		for (int32_t k = 0; k < count; ++k, --row) {
			draw_at(c, self.bulbs()[u32(k)], surface, bulbs_x, 0);
			draw_title(c, self, labels::rank_titles + 4 * u32(k), self.banners()[0].height() * row + r.text_dy + r.top);
		}
	};
	if (elapsed < smash_start) {
		self.bulb_sounded() = -1;
		draw_at(c, self.banners()[0], surface, bx, floor_y);
	} else if (elapsed - smash_start < smash_length) {
		const int32_t since = elapsed - smash_start;
		if (!frame_ms) divide_error(c, "rank_view_draw_smash");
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
				sound_bulb(c, at * 1000, fourteenth);
				self.bulb_sounded() = at;
			}
			draw_at(c, self.bulbs()[u32(at)], surface, bulbs_x, 0);
		}
		int32_t y;
		if (frame < 13) {
			y = civ3::ftol(static_cast<double>(floor_y));
		} else {
			const double up = static_cast<double>(raised_y - floor_y) * rise + static_cast<double>(floor_y);
			y = civ3::ftol(std::floor(up) - one);
		}
		draw_at(c, self.banners()[1], surface, bx, y);
		if (y == raised_y) draw_title(c, self, labels::rank_titles + 4 * u32(at), r.text_dy + y);
	} else {
		frame = static_cast<int32_t>(frames_of(self.flcs()[RankView::smash])) - 1;
		draw_at(c, self.banners()[1], surface, bx, raised_y);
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
		direct<game::play_sound_effect>(c, smash_sound);
	}
}

void rank_view_draw_result(rc::Cpu& c, RankView self, int32_t elapsed) {
	set_font(c, self, heading_font);
	// The bulbs, from none to most_lit: none where fewer than most_lit are none or fewer.
	const double f = std::floor(score_bulbs(c));
	const bool none = f < most_lit && !(f > 0.0);
	const int32_t lit = civ3::ftol(none ? 0.0 : bulbs_held(c));
	const Rows r = lay_out(c, self);
	set_font(c, self, rank_font);
	const Surface surface = self.form().surface();
	for (int32_t k = 0, row = RankView::bulb_count; k < lit; ++k, --row) {
		draw_title(c, self, labels::rank_titles + 4 * u32(k), self.banners()[0].height() * row + r.text_dy + r.top);
		draw_at(c, self.bulbs()[u32(k)], surface, bulbs_x, 0);
	}
	const int32_t blink = elapsed % blink_cycle;
	const int32_t bx = banner_x(self);
	const int32_t row = RankView::bulb_count - lit;
	if (blink > blink_on) {
		if (lit != self.bulb_sounded()) {
			sound_bulb(c, lit * 1000, fourteenth);
			self.bulb_sounded() = lit;
		}
		draw_at(c, self.bulbs()[u32(lit)], surface, bulbs_x, 0);
		draw_at(c, self.banners()[1], surface, bx, self.banners()[0].height() * row + r.top);
	} else {
		self.bulb_sounded() = -1;
		draw_at(c, self.banners()[0], surface, bx, self.banners()[0].height() * row + r.top);
		if (blink < blink_fade) {
			const float tint = static_cast<float>(one - static_cast<double>(blink) * static_cast<double>(fade_a_ms));
			draw_tinted(c, self.bulbs()[u32(lit)], surface, bulbs_x, 0, tint);
			draw_tinted(c, self.banners()[1], surface, bx, self.banners()[0].height() * row + r.top, tint);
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
			direct<game::play_sound_effect>(c, death_sound);
		}
	} else if (lit >= cheers_from) {
		draw_warrior(c, self, RankView::victory, frame_of(RankView::victory, RankView::victory));
		if (!self.victory_sounded()) {
			self.victory_sounded() = 1;
			direct<game::play_sound_effect>(c, victory_sound);
		}
	} else {
		draw_warrior(c, self, RankView::scratch, frame_of(RankView::scratch, RankView::scratch));
		if (!self.result_sounded()) {
			self.result_sounded() = 1;
			direct<game::play_sound_effect>(c, scratch_sound);
		}
	}
}

namespace {

bool in_close_box(rc::Cpu& c, int32_t x, int32_t y) {
	const Sprite box = art_assets::exit_box_sprite(c);
	return x >= close_x && x < box.width() + close_x && y >= close_y && y < box.height() + close_y;
}

} // namespace

void rank_view_mouse_move(rc::Cpu& c, RankView self, int32_t x, int32_t y) {
	if (!in_close_box(c, x, y)) {
		self.hovered() = -1;
		return;
	}
	if (self.hovered() != RankView::close_box && direct<engine::feedback_on>(c))
		direct<engine::feedback_play>(c, ::civ3::source_literals::str_mouseoverleft.ptr());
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
	direct<crt::eh_vector_destructor_iterator>(c, self.players()[0].ptr(), uint32_t{sizeof(FlcPlayerLayout)}, 4,
	                                          code_of<&engine::flc_player_destruct>());
	direct<crt::eh_vector_destructor_iterator>(c, self.flcs()[0].ptr(), uint32_t{sizeof(FlcLayout)}, 4, code_of<&engine::flc_destruct>());
	direct<crt::eh_vector_destructor_iterator>(c, self.bulbs()[0].ptr(), Sprite::size, RankView::bulb_count,
	                                          code_of<&engine::sprite_destruct>());
	direct<crt::eh_vector_destructor_iterator>(c, self.banners()[0].ptr(), Sprite::size, 2, code_of<&engine::sprite_destruct>());
	self.background().vtable() = CIV3_VTABLE(sprite_vtable);
	direct<engine::sprite_release>(c, self.background());
	direct<engine::form_destruct>(c, self.form());
}

// Slot 0 deletes the full object. The surface part's slot 3 adjusts this.
gaddr<RankView> rank_view_delete(rc::Cpu& c, RankView self, uint32_t flags) {
	direct<rank_view_destruct>(c, self);
	if (flags & 1) direct<crt::operator_delete>(c, self.ptr());
	return self.ptr();
}

gaddr<RankView> rank_view_part_delete(rc::Cpu& c, Surface part, uint32_t flags) {
	return direct<rank_view_delete>(c, Form::from_surface(part).as<RankView>(), flags);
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


CIV3_ADAPTER(rank_view_delete, civ3::ui::rank_view_delete);
CIV3_ADAPTER(rank_view_part_delete, civ3::ui::rank_view_part_delete);
