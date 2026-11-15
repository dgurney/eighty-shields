// The spaceship screen (civ3/include/civ3/ui/advisor_spaceship.h).

#include "civ3/crt/format.h"
#include "civ3/ui/advisor_spaceship.h"

#include <array>
#include <cstring>

#include "civ3/crt/runtime.h"
#include "civ3/crt/strings.h"
#include "civ3/game/biq/building.h"
#include "civ3/game/city.h"
#include "civ3/game/game.h"
#include "civ3/game/player.h"
#include "civ3/override.h"
#include "civ3/ui/screen_lifetimes.h"

CIV3_HAND_WRITTEN(building_civilopedia_kind);
CIV3_HAND_WRITTEN(city_order_cost);
CIV3_HAND_WRITTEN(city_shields_toward_order);
CIV3_HAND_WRITTEN(form_reset);
CIV3_RECOMPILED(mp_poll);
CIV3_HAND_WRITTEN(pump_keyboard);
CIV3_HAND_WRITTEN(pump_mouse);
CIV3_HAND_WRITTEN(sprite_release);
CIV3_HAND_WRITTEN(surface_release);
CIV3_HAND_WRITTEN(window_dismiss);
CIV3_HAND_WRITTEN(window_open);
CIV3_HAND_WRITTEN(window_shown);
CIV3_HAND_WRITTEN(city_can_build_improvement);
CIV3_HAND_WRITTEN(city_next_in_queue);
CIV3_HAND_WRITTEN(city_queue_add);
CIV3_HAND_WRITTEN(city_queue_set);
CIV3_HAND_WRITTEN(city_set_production);
CIV3_HAND_WRITTEN(city_turns_to_build);
CIV3_HAND_WRITTEN(city_zoom_to);
CIV3_HAND_WRITTEN(civilopedia_link);
CIV3_HAND_WRITTEN(civilopedia_open);
CIV3_HAND_WRITTEN(civilopedia_show_entry);
CIV3_HAND_WRITTEN(get_popup_form);
CIV3_HAND_WRITTEN(is_multiplayer);
CIV3_RECOMPILED(mp_message_make);
CIV3_RECOMPILED(mp_message_send);
CIV3_HAND_WRITTEN(feedback_play);
CIV3_HAND_WRITTEN(play_sound_effect);
CIV3_HAND_WRITTEN(player_civ_formal_name);
CIV3_HAND_WRITTEN(player_civ_noun);
CIV3_HAND_WRITTEN(player_has_tech);
CIV3_HAND_WRITTEN(popup_add_choice);
CIV3_HAND_WRITTEN(popup_add_text);
CIV3_HAND_WRITTEN(popup_clear_choices);
CIV3_HAND_WRITTEN(popup_set_title);
CIV3_HAND_WRITTEN(popup_show);
CIV3_HAND_WRITTEN(region_map_at);
CIV3_HAND_WRITTEN(feedback_on);
CIV3_HAND_WRITTEN(spaceship_screen_close);
CIV3_HAND_WRITTEN(spaceship_screen_fill);
CIV3_HAND_WRITTEN(surface_construct);
CIV3_HAND_WRITTEN(surface_destruct);
CIV3_HAND_WRITTEN(surface_init);
CIV3_HAND_WRITTEN(surface_set_style_brackets);
CIV3_HAND_WRITTEN(window_set_rect);
CIV3_HAND_WRITTEN(font_get);
CIV3_HAND_WRITTEN(scenario_resolve);
CIV3_HAND_WRITTEN(pcx_read);
CIV3_HAND_WRITTEN(sprite_copy_surface);
CIV3_HAND_WRITTEN(sprite_draw_keyed);
CIV3_HAND_WRITTEN(spaceship_screen_update);
CIV3_HAND_WRITTEN(sprite_draw);
CIV3_HAND_WRITTEN(sprite_draw_tinted);
CIV3_HAND_WRITTEN(surface_draw_text);
CIV3_HAND_WRITTEN(surface_draw_text_centered_at);
CIV3_HAND_WRITTEN(surface_draw_text_right);
CIV3_HAND_WRITTEN(surface_fill);
CIV3_HAND_WRITTEN(surface_get_pixel);
CIV3_HAND_WRITTEN(surface_reset_links);
CIV3_HAND_WRITTEN(surface_set_font);
CIV3_HAND_WRITTEN(surface_set_style0);
CIV3_HAND_WRITTEN(surface_text_width);
CIV3_HAND_WRITTEN(text_buffer_check_ptr);
CIV3_HAND_WRITTEN(text_param_int);
CIV3_HAND_WRITTEN(text_param_string);
CIV3_HAND_WRITTEN(window_fill_rect);
CIV3_HAND_WRITTEN(window_set_cursor);
CIV3_HAND_WRITTEN(window_set_cursor_image);
CIV3_HAND_WRITTEN(window_show);

namespace civ3::ui {

namespace {

// The screen's fields past its form.
struct Ship {
	static constexpr uint32_t regions = 0x328, hot_spots = 0x574;
	static constexpr uint32_t font = 0x82c, underlined_font = 0x830, background = 0x834, parts = 0x860, bar = 0xb4c;
	static constexpr uint32_t launch_sprites = 0xb78, launched_sprites = 0xbfc, info_sprites = 0xc80;
	static constexpr uint32_t tick = 0xd04, started = 0xd08, state = 0xd30, alpha = 0xd58, color = 0xd80;
	static constexpr uint32_t kept_key = 0xda8, hover = 0xdac, built = 0xdb0, building = 0xdb4, city = 0xddc, slot = 0xe04;
	static constexpr uint32_t progress = 0xe2c, loaded = 0xe54, closing = 0xe55, animating = 0xe56, locked = 0xe57;
};

// What the hot spots hold besides a part's index.
constexpr int32_t info_spot = 0xfc, close_spot = 0xfd, launch_spot = 0xfe, no_spot = 0xff;
constexpr uint32_t all_parts = 0x3ff;
constexpr uint32_t arrow_cursor = 0x7f00, link_cursor = 0x7f89, hand_preference = 0x80000;
// A text page of a spaceship's part's (kind 5), and a tech's (6).
constexpr uint32_t part_page = 5, tech_page = 6;

// The art's parts by which of the ten they show, or the last by all the
// parts of its bits.
constexpr std::array<uint32_t, 17> part_bits = {16, 1, 16, 512, 2, 32, 64, 4, 128, 256, 8, 512, 512, 1006, 16, 1, 16};

constexpr uint32_t building_name = 0x44, building_part = 0xd8, building_tech = 0xdc, city_name = 0x1e0;

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

int32_t i32(rc::Cpu& c, uint32_t at) { return static_cast<int32_t>(rc::rd32(c.mem, at)); }

uint32_t jgl_mode(rc::Cpu& c) { return call_virtual(c, rc::rd32(c.mem, globals::jgl), 0xb4); }

// A colour of the drawing's, in the screen's pixels' format.
uint32_t pixel(rc::Cpu& c, uint32_t r, uint32_t g, uint32_t b) {
	r &= 0xff;
	g &= 0xff;
	b &= 0xff;
	return jgl_mode(c) == 1 ? 0x80000000u | (r >> 3) << 11 | (g >> 2) << 5 | b >> 3 : 0x80000000u | (r >> 3) << 10 | (g >> 3) << 5 | b >> 3;
}

// One of two colours by the screen's pixels' format.
uint32_t either(rc::Cpu& c, uint32_t wide, uint32_t narrow) { return jgl_mode(c) == 1 ? wide : narrow; }

// Whether the float at `at` is above 0, by the x87's compare, whose condition
// codes the original leaves behind.
bool above_zero(rc::Cpu& c, uint32_t at) {
	const double v = static_cast<double>(Field<float>(c.mem, at).get());
	rc::fcom(c, v, 0.0);
	return v > 0.0;
}

uint32_t label(rc::Cpu& c, uint32_t at) {
	return call_method(c, civ3_text_buffer_check_ptr, globals::text_buffer, {rc::rd32(c.mem, rc::rd32(c.mem, globals::text_labels) + at)});
}

uint32_t building_of(rc::Cpu& c, int32_t b) { return rc::rd32(c.mem, globals::scenario_buildings) + 0x110 * u32(b); }

uint32_t length_of(rc::Cpu& c, uint32_t text) { return static_cast<uint32_t>(std::strlen(ptr(c, text))); }

void append(rc::Cpu& c, uint32_t text) { copy_str(c, globals::temp_str + length_of(c, globals::temp_str), text); }

void set_style(rc::Cpu& c, uint32_t surface, uint32_t color) {
	call_method(c, civ3_surface_set_style0, surface, {color, u32(-1), 2, 2});
}

void draw_at(rc::Cpu& c, uint32_t surface, uint32_t sprite, int32_t x, int32_t y) {
	call_method(c, civ3_sprite_draw, sprite, {surface, u32(x), u32(y), 0});
}

void draw_centered(rc::Cpu& c, uint32_t surface, uint32_t text, int32_t x, int32_t y) {
	call_method(c, civ3_surface_draw_text_centered_at, surface, {text, u32(x), u32(y), length_of(c, text)});
}

void draw_left(rc::Cpu& c, uint32_t surface, uint32_t text, int32_t x, int32_t y) {
	call_method(c, civ3_surface_draw_text, surface, {text, u32(x), u32(y), length_of(c, text)});
}

// "$LINK<name=entry>" onto the game's temporary string.
void append_link(rc::Cpu& c, uint32_t name) {
	rc::wr8(c.mem, globals::temp_str, 0);
	append(c, globals::str_link_open);
	append(c, name);
}

void append_link_end(rc::Cpu& c, int32_t entry) {
	append(c, globals::str_link_equals);
	crt::write_decimal(c, globals::temp_str + length_of(c, globals::temp_str), entry);
	append(c, globals::str_link_close);
}

void play_if_sounds(rc::Cpu& c, uint32_t name) {
	if (call(c, civ3_feedback_on)) call(c, civ3_feedback_play, {name});
}

// The part's city gives up the part, its order to the next of its queue or
// else its AI's, or the queue's place it held.
void take_from_city(rc::Cpu& c, uint32_t self, int32_t part) {
	const int32_t held = i32(c, self + Ship::city + 4 * u32(part));
	if (held == -1) return;
	const uint32_t city = the_city_list(c).object(held);
	const int32_t slot = i32(c, self + Ship::slot + 4 * u32(part));
	if (slot == 0) {
		if (!static_cast<uint8_t>(call_method(c, civ3_city_next_in_queue, city))) call_virtual(c, city, 0x58, {0});
	} else {
		call_method(c, civ3_city_queue_set, city, {1, rc::rd32(c.mem, self + Ship::building + 4 * u32(part)), u32(slot - 1), 0});
	}
}

} // namespace

void spaceship_screen_animate(rc::Cpu& c, Form self) {
	const uint32_t f = self.addr;
	const int32_t hover = i32(c, f + Ship::hover);
	for (uint32_t k = 0; k < 10; ++k) {
		const uint32_t alpha = f + Ship::alpha + 4 * k, color = f + Ship::color + 4 * k, state = f + Ship::state + 4 * k;
		const bool ready = (rc::rd32(c.mem, f + Ship::built) >> k & 1) || i32(c, f + Ship::city + 4 * k) != -1;
		const uint32_t base = globals::spaceship_colors + (ready ? 0xc : 0);
		const int32_t r = i32(c, base), g = i32(c, base + 4), b = i32(c, base + 8);
		const uint32_t lit_r = ready ? 0xe8 : 0x44, lit_g = ready ? 0x65 : 0x8c, lit_b = ready ? 0x22 : 0xcb;
		const float progress = Field<float>(c.mem, f + Ship::progress + 4 * k).get();
		rc::wr32(c.mem, alpha, rc::rd32(c.mem, f + Ship::progress + 4 * k));
		rc::fcom(c, static_cast<double>(progress), 0.5);
		// The glow on top of it: to full under the mouse.
		float glow = static_cast<float>(static_cast<double>(progress) > 0.5 ? 1.0 - static_cast<double>(progress) : 0.5);
		const auto add_glow = [&] {
			Field<float>(c.mem, alpha).set(static_cast<float>(static_cast<double>(glow) + static_cast<double>(Field<float>(c.mem, alpha).get())));
		};
		const auto lit = [&] { rc::wr32(c.mem, color, pixel(c, lit_r, lit_g, lit_b)); };
		const auto brightest = [&] {
			add_glow();
			rc::wr32(c.mem, color, pixel(c, u32(r) + lit_r, u32(g) + lit_g, u32(b) + lit_b));
		};
		const auto blend = [&](double share) {
			// Blue, green and red in that order, as the x87's truncations are.
			const uint32_t mix_b = lit_b + static_cast<uint32_t>(rc::fist_trunc<int64_t>(c, static_cast<double>(b) * share));
			const uint32_t mix_g = lit_g + static_cast<uint32_t>(rc::fist_trunc<int64_t>(c, static_cast<double>(g) * share));
			const uint32_t mix_r = lit_r + static_cast<uint32_t>(rc::fist_trunc<int64_t>(c, static_cast<double>(r) * share));
			const uint32_t mixed = pixel(c, mix_r, mix_g, mix_b);
			add_glow();
			rc::wr32(c.mem, color, mixed);
		};
		const int32_t fading = i32(c, state);
		if (fading == 0) {
			if (hover == static_cast<int32_t>(k))
				brightest();
			else
				lit();
			continue;
		}
		const int32_t ticks = static_cast<int32_t>(rc::rd32(c.mem, f + Ship::tick) - rc::rd32(c.mem, f + Ship::started + 4 * k));
		rc::wr8(c.mem, f + Ship::animating, 1);
		if (fading == 1) {
			if (ticks > 8) {
				rc::wr32(c.mem, state, 0);
				brightest();
			} else {
				const double share = static_cast<double>(ticks) * 0.125;
				glow = static_cast<float>(static_cast<double>(glow) * share);
				blend(share);
			}
		} else if (ticks > 0x10) {
			rc::wr32(c.mem, state, 0);
			lit();
		} else {
			const double share = static_cast<double>(ticks) * 0.0625;
			glow = static_cast<float>(static_cast<double>(glow) - static_cast<double>(glow) * share);
			blend(1.0 - share);
		}
	}
}

void spaceship_screen_draw(rc::Cpu& c, Form self) {
	const uint32_t f = self.addr, surface = f + Form::surface_at;
	const auto spot = [&] { return i32(c, f + Ship::hover); };
	rc::wr8(c.mem, f + Ship::animating, 0);
	const int32_t left = (Field<int32_t>(c.mem, globals::screen_width).get() - 0x400) / 2;
	const int32_t top = (Field<int32_t>(c.mem, globals::screen_height).get() - 0x300) / 2;
	const auto built = [&] { return rc::rd32(c.mem, f + Ship::built); };
	draw_at(c, surface, f + Ship::background, left, top);
	const uint32_t launch_text = label(c, 0x6ec);
	// The launch button, and its colour, with all parts built; else the
	// button's art with the close button's.
	uint32_t sprite;
	if ((built() & all_parts) == all_parts) {
		set_style(c, surface, either(c, 0x8000f721, 0x80007b81));
		sprite = f + Ship::launched_sprites + (spot() == launch_spot ? 0x2c : 0);
	} else {
		set_style(c, surface, either(c, 0x80004479, 0x80002239));
		sprite = f + Ship::launch_sprites + (spot() == launch_spot ? 0x2c : 0);
		draw_at(c, surface, globals::exit_box_sprite, left + 0x3b8, top + 0x2ce);
		draw_at(c, surface, globals::close_button_sprites + (spot() == close_spot ? 0x2c : 0), left + 0x3d5, top + 0x2dd);
	}
	draw_at(c, surface, sprite, left + 0x30f, top + 0x1d5);
	if (launch_text) draw_centered(c, surface, launch_text, left + 0x35a, top + 0x1f6 - i32(c, rc::rd32(c.mem, f + Ship::font) + 0x10) / 2);
	draw_at(c, surface, f + Ship::info_sprites + (spot() == info_spot ? 0x2c : 0), left + 0x319, top + 0x171);
	call_method(c, civ3_surface_set_font, surface, {rc::rd32(c.mem, f + Ship::font), 0, 0, 0});
	set_style(c, surface, either(c, 0x80004479, 0x80002239));
	const int32_t line_height = i32(c, rc::rd32(c.mem, surface + 0x5c) + 0x10);
	if (const uint32_t info = label(c, 0x72c)) draw_left(c, surface, info, left + 0x341, (0x20 - line_height) / 2 + top + 0x171);
	call_method(c, civ3_surface_reset_links, surface);
	direct<spaceship_screen_animate>(c, self);
	// The parts built, whole, and those being built, by their fades. A sprite
	// of no single part reads the place before the first's alpha (the last
	// state), which the original compares as a float.
	for (uint32_t j = 0; j < part_bits.size(); ++j) {
		const uint32_t bits = part_bits[j], part = f + Ship::parts + 0x2c * j;
		int32_t index = -1;
		if (bits && !(bits & (bits - 1))) {
			for (uint32_t v = bits >> 1; v; v >>= 1) ++index;
			++index;
		}
		if ((bits & built()) == bits) {
			draw_at(c, surface, part, left, top);
		} else {
			const uint32_t alpha = f + Ship::alpha + 4 * u32(index);
			if (above_zero(c, alpha))
				call_method(c, civ3_sprite_draw_tinted, part, {surface, u32(left), u32(top), rc::rd32(c.mem, alpha), 0, 0});
		}
	}
	set_style(c, surface, either(c, 0x80004479, 0x80002239));
	const uint32_t font = rc::rd32(c.mem, f + Ship::font);
	call_method(c, civ3_surface_set_font, surface, {font, font, font, rc::rd32(c.mem, f + Ship::underlined_font)});
	if (const uint32_t text = label(c, 0x6dc)) draw_centered(c, surface, text, left + 0xf1, top + 0x1ff);
	if (const uint32_t text = label(c, 0x6e4)) draw_centered(c, surface, text, left + 0x2e0, top + 0x4d);
	if (const uint32_t text = label(c, 0x6e0)) draw_centered(c, surface, text, left + 0x2e0, top + 0xff);
	for (uint32_t k = 0; k < 10; ++k) {
		const int32_t row = top + 0xb4 + 0x19 * static_cast<int32_t>(k);
		const int32_t x = left + (k < 4 ? 0xaa : 0x299);
		const int32_t y = k < 4 ? row + 0x164 : k >= 6 ? row - 0xe4 : row;
		const int32_t b = i32(c, f + Ship::building + 4 * k);
		const uint32_t row_color = f + Ship::color + 4 * k;
		const int32_t tech = i32(c, building_of(c, b) + building_tech);
		const Player me = player(c, rc::rd32(c.mem, globals::screen_player));
		if (tech != -1 && !static_cast<uint8_t>(call_method(c, civ3_player_has_tech, me.addr, {u32(tech)}))) {
			// The tech it needs, with a link to its page.
			const uint32_t entry = call_method(c, civ3_civilopedia_link, globals::civilopedia,
			                                   {rc::rd32(c.mem, building_of(c, b) + building_tech), tech_page});
			set_style(c, surface, rc::rd32(c.mem, row_color));
			rc::wr8(c.mem, globals::temp_str, 0);
			const uint32_t record = rc::rd32(c.mem, rc::rd32(c.mem, globals::civilopedia + 0x9178) + 4 * entry);
			civ3::crt::format(c, globals::temp_str, globals::str_spaceship_needs,
				civ3::crt::string_arg(c, label(c, 0x6e8)),
				civ3::crt::string_arg(c, record + 4),
				static_cast<int32_t>(entry));
			draw_centered(c, surface, globals::temp_str, x + 0x47, y);
			continue;
		}
		uint32_t name = building_of(c, b) + building_name;
		set_style(c, surface, rc::rd32(c.mem, row_color));
		// "SS " before a part's name goes.
		const uint32_t prefix_length = length_of(c, label(c, 0x710));
		if (!std::strncmp(ptr(c, label(c, 0x710)), ptr(c, name), prefix_length)) name += 3;
		call_method(c, civ3_surface_draw_text_right, surface, {name, u32(x - 0xd), u32(y), length_of(c, name)});
		const uint32_t progress = f + Ship::progress + 4 * k;
		const auto fill = [&](int32_t at_x, int32_t at_y, int32_t width, int32_t height, uint32_t color) {
			call_method(c, civ3_window_fill_rect, f, {u32(at_x), u32(at_y), u32(width), u32(height), color});
		};
		const bool some = above_zero(c, progress);
		fill(x, y + 2, 0x8e, 8, some ? either(c, 0x8000cac6, 0x80006566) : either(c, 0x80006330, 0x80003190));
		rc::wr8(c.mem, globals::temp_str, 0);
		if (!some && i32(c, f + Ship::city + 4 * k) == -1) {
			civ3::crt::format(c, globals::temp_str, globals::str_spaceship_unbuilt, civ3::crt::string_arg(c, label(c, 0x6f8)));
			draw_left(c, surface, globals::temp_str, x + 0x9b, y);
			fill(x + 1, y + 3, 0x8c, 6, either(c, 0x80003188, 0x800018c8));
		} else {
			draw_at(c, surface, f + Ship::bar, x + 1, y + 3);
			if (built() >> k & 1) {
				set_style(c, surface, either(c, 0x80001783, 0x80000bc3));
				append(c, label(c, 0x6f4));
				draw_left(c, surface, globals::temp_str, x + 0x9b, y);
			} else {
				const int32_t built_by = i32(c, f + Ship::city + 4 * k);
				const uint32_t city = the_city_list(c).object(built_by);
				const int32_t slot = i32(c, f + Ship::slot + 4 * k);
				if (slot != 0) {
					const uint32_t in_queue = label(c, 0x70c);
					civ3::crt::format(c, globals::temp_str, globals::str_spaceship_queued,
						civ3::crt::string_arg(c, city + city_name),
						civ3::crt::string_arg(c, in_queue),
						static_cast<int32_t>(u32(slot + 1)));
				} else {
					const uint32_t turns = label(c, 0x370);
					const uint32_t count = call_method(c, civ3_city_turns_to_build, city, {1, u32(b), 1});
					civ3::crt::format(c, globals::temp_str, globals::str_spaceship_turns,
						civ3::crt::string_arg(c, city + city_name),
						static_cast<int32_t>(count),
						civ3::crt::string_arg(c, turns));
				}
				// The bar from its right end, 140 wide when whole.
				const float share = Field<float>(c.mem, progress).get();
				rc::fcom(c, static_cast<double>(share), 1.0);
				const double whole = static_cast<double>(share) < 1.0 ? static_cast<double>(share) : 1.0;
				const int32_t start = x - static_cast<int32_t>(rc::fist_trunc<int64_t>(c, whole * -140.0)) + 1;
				fill(start, y + 3, x - start + 0x8d, 6, either(c, 0x80003188, 0x800018c8));
				draw_left(c, surface, globals::temp_str, x + 0x9b, y);
			}
		}
		// The row's hot spot: the name's, the bar's and the text's.
		const int32_t height = i32(c, rc::rd32(c.mem, f + Ship::font) + 0x10) + 4;
		const int32_t name_width = static_cast<int32_t>(call_method(c, civ3_surface_text_width, surface, {name}));
		const int32_t text_width = static_cast<int32_t>(call_method(c, civ3_surface_text_width, surface, {globals::temp_str}));
		const int32_t width = name_width + text_width + 0xa8;
		const int32_t again = static_cast<int32_t>(call_method(c, civ3_surface_text_width, surface, {name}));
		call_method(c, civ3_surface_fill, f + Ship::hot_spots, {u32(x - again - 0xd), u32(y), u32(width), u32(height), k});
	}
	call_virtual(c, f, 0x128);
}

void spaceship_screen_mouse_move(rc::Cpu& c, Form self, int32_t x, int32_t y) {
	const uint32_t f = self.addr;
	const int32_t old = i32(c, f + Ship::hover);
	int32_t now = static_cast<int32_t>(call_method(c, civ3_surface_get_pixel, f + Ship::hot_spots, {u32(x), u32(y)}));
	if (now == no_spot) now = -1;
	rc::wr32(c.mem, f + Ship::hover, u32(now));
	if (now == -1) {
		now = static_cast<int32_t>(call_method(c, civ3_region_map_at, f + Ship::regions, {u32(x), u32(y), 0, 0}));
		rc::wr32(c.mem, f + Ship::hover, u32(now));
	}
	if (now == info_spot) {
		if (the_game(c).preferences() & hand_preference)
			call_method(c, civ3_window_set_cursor_image, f,
			            {globals::city_cursor, rc::rd32(c.mem, globals::city_cursor_x), rc::rd32(c.mem, globals::city_cursor_y)});
		if (now == old) return;
		play_if_sounds(c, globals::str_mouseoverleftright);
	} else if (now != -1 && now < info_spot) {
		if (now != old) play_if_sounds(c, globals::str_mouseoverleftright);
		call_method(c, civ3_window_set_cursor, f, {link_cursor});
	} else {
		if (now != -1 && now != old) play_if_sounds(c, globals::str_mouseoverleft);
		call_method(c, civ3_window_set_cursor, f, {arrow_cursor});
	}
	if (now == old) return;
	const int32_t tick = i32(c, f + Ship::tick);
	if (old >= 0 && old < 10) {
		call(c, civ3_play_sound_effect, {0x22});
		rc::wr32(c.mem, f + Ship::state + 4 * u32(old), u32(-1));
		rc::wr32(c.mem, f + Ship::started + 4 * u32(old), u32(tick));
	}
	if (now >= 0 && now < 10) {
		call(c, civ3_play_sound_effect, {0x21});
		rc::wr32(c.mem, f + Ship::state + 4 * u32(now), 1);
		rc::wr32(c.mem, f + Ship::started + 4 * u32(now), u32(tick));
	}
	call_virtual(c, f, Window::refresh);
}

int32_t spaceship_screen_key(rc::Cpu& c, Form self, uint32_t, int32_t key) {
	const uint32_t f = self.addr;
	if (rc::rd8(c.mem, f + Ship::locked)) return 1;
	if (key == 0xd || key == 0x1b) {
		rc::wr8(c.mem, f + Ship::closing, 1);
		return 1;
	}
	// F1 to F9 and F11.
	if ((key >= 0x70 && key <= 0x78) || key == 0x7a) {
		rc::wr32(c.mem, f + Ship::kept_key, u32(key));
		rc::wr8(c.mem, f + Ship::closing, 1);
		return 1;
	}
	return 0;
}

int32_t spaceship_screen_open_page(rc::Cpu& c, Form, uint32_t, uint32_t page) {
	call_method(c, civ3_civilopedia_open, globals::civilopedia, {page, 1});
	return 0;
}

int32_t spaceship_screen_show_entry(rc::Cpu& c, Form, uint32_t, uint32_t entry) {
	call_method(c, civ3_civilopedia_show_entry, globals::civilopedia, {entry, 1});
	return 0;
}

void spaceship_screen_click(rc::Cpu& c, Form self, int32_t x, int32_t y) {
	const uint32_t f = self.addr;
	const int32_t spot = static_cast<int32_t>(call_method(c, civ3_surface_get_pixel, f + Ship::hot_spots, {u32(x), u32(y)}));
	if (spot == no_spot) return;
	if (spot >= info_spot && spot <= launch_spot) {
		call_virtual(c, f, 0xd4, {u32(spot)});
		return;
	}
	if (spot < 0 || spot >= Field<int32_t>(c.mem, globals::scenario_spaceship_part_count).get()) return;
	if (rc::rd32(c.mem, f + Ship::built) >> (spot & 31) & 1) return;
	const uint32_t part = u32(spot);
	const auto building = [&] { return rc::rd32(c.mem, f + Ship::building + 4 * part); };
	const auto held_by = [&] { return i32(c, f + Ship::city + 4 * part); };
	const uint32_t popup = call(c, civ3_get_popup_form);
	call_method(c, civ3_popup_clear_choices, popup, {0x42, 0});
	call(c, civ3_play_sound_effect, {0x24});
	// The cities of the player's that can build it, but the one that does.
	int32_t choices = 0;
	const IdList list = the_city_list(c);
	for (int32_t id = 0; id <= list.last(); ++id) {
		const uint32_t at = list.object(id);
		if (!at || City(c, at).owner() != rc::rd32(c.mem, globals::screen_player)) continue;
		if (!static_cast<uint8_t>(call_method(c, civ3_city_can_build_improvement, at, {building(), 0}))) continue;
		if (id == held_by()) continue;
		++choices;
		rc::wr8(c.mem, globals::temp_str, 0);
		const uint32_t turns = label(c, 0x370);
		const uint32_t slow = call_method(c, civ3_city_turns_to_build, at, {1, building(), 0});
		const uint32_t fast = call_method(c, civ3_city_turns_to_build, at, {1, building(), 1});
		civ3::crt::format(c, globals::temp_str, globals::str_spaceship_city_turns,
			civ3::crt::string_arg(c, at + city_name),
			static_cast<int32_t>(fast),
			static_cast<int32_t>(slow),
			civ3::crt::string_arg(c, turns));
		call_method(c, civ3_popup_add_choice, popup + 0x1468, {globals::temp_str, u32(id)});
	}
	if (choices == 0) {
		const uint32_t entry = call_method(c, civ3_civilopedia_link, globals::civilopedia, {building(), part_page});
		call_method(c, civ3_popup_add_choice, popup + 0x1468, {label(c, 0x6fc), entry});
	}
	call_method(c, civ3_popup_set_title, popup, {label(c, 0x700)});
	const int32_t chosen = static_cast<int32_t>(call_method(c, civ3_popup_show, popup, {0, 0}));
	if (chosen == -1) return;
	if (choices == 0) {
		call_method(c, civ3_civilopedia_show_entry, globals::civilopedia, {u32(chosen), 1});
		return;
	}
	const uint32_t at = list.object(chosen);
	const City city(c, at);
	call(c, civ3_text_param_string, {0, at + city_name, u32(-1), u32(-1)});
	// The parameters of its question: what it builds now, with its link and
	// its name, how many turns' worth its queue holds, and the part's.
	const int32_t order_id = city.order().id();
	const int32_t kind = city.order().type() == 1 ? static_cast<int32_t>(call(c, civ3_building_civilopedia_kind, {u32(order_id)})) : 9;
	const uint32_t entry = call_method(c, civ3_civilopedia_link, globals::civilopedia, {u32(order_id), u32(kind)});
	const auto entries = [&] { return rc::rd32(c.mem, globals::civilopedia + 0x9178); };
	append_link(c, rc::rd32(c.mem, entries() + 4 * entry) + 4);
	append_link_end(c, static_cast<int32_t>(entry));
	call(c, civ3_text_param_string, {1, globals::temp_str, u32(-1), u32(-1)});
	call(c, civ3_text_param_string, {2, rc::rd32(c.mem, entries() + 4 * entry) + 4, u32(-1), u32(-1)});
	call(c, civ3_text_param_int, {0, u32(city.queue_count())});
	append_link(c, building_of(c, static_cast<int32_t>(building())) + building_name);
	append_link_end(c, static_cast<int32_t>(call_method(c, civ3_civilopedia_link, globals::civilopedia, {building(), part_page})));
	call(c, civ3_text_param_string, {5, globals::temp_str, u32(-1), u32(-1)});
	call(c, civ3_text_param_string, {4, building_of(c, static_cast<int32_t>(building())) + building_name, u32(-1), u32(-1)});
	const uint32_t queue_text = label(c, city.queue_count() == 1 ? 0x708 : 0x704);
	call(c, civ3_text_param_string, {3, queue_text, u32(-1), u32(-1)});
	call_method(c, civ3_surface_reset_links, popup + Form::surface_at);
	call_virtual(c, popup, Window::reset, {globals::script_path, globals::str_ssview_switch_prod, u32(-1), 0, 0x40, 0});
	const int32_t answer = static_cast<int32_t>(call_method(c, civ3_popup_show, popup, {0, 0}));
	if (static_cast<uint8_t>(call(c, civ3_is_multiplayer))) {
		direct<mp_send_spaceship_choice>(c, globals::mp_object, city.id(), held_by(),
		                                 i32(c, f + Ship::slot + 4 * part), static_cast<int32_t>(building()), answer);
		return;
	}
	switch (answer) {
	case -1:
		return;
	case 0:
		call_method(c, civ3_spaceship_screen_close, f);
		call(c, civ3_window_show, {globals::main_screen});
		call_method(c, civ3_city_zoom_to, at, {0});
		call_method(c, civ3_spaceship_screen_update, f, {0});
		return;
	case 1:
		take_from_city(c, f, spot);
		call_method(c, civ3_city_set_production, at, {1, building(), 1});
		break;
	case 2:
		take_from_city(c, f, spot);
		call_method(c, civ3_city_queue_add, at, {1, building(), 0, 1});
		break;
	case 3:
		take_from_city(c, f, spot);
		call_method(c, civ3_city_queue_add, at, {1, building(), u32(-1), 1});
		break;
	default:
		break;
	}
	call_method(c, civ3_spaceship_screen_fill, f);
	call_virtual(c, f, Window::refresh);
}

namespace {

// The game's rules allow a space race (Game::flags).
constexpr uint32_t allows_space_race = 0x2;
// The sound of the screen's opening and closing.
constexpr uint32_t door_sound = 0x15;

} // namespace

void spaceship_screen_update(rc::Cpu& c, Form self, bool locked) {
	constexpr uint32_t depth = 0xc;
	const uint32_t f = self.addr;
	if (static_cast<uint8_t>(call_at(c, depth, civ3_is_multiplayer)) &&
	    method_at(c, depth, civ3_window_shown, globals::right_click_menu))
		method_at(c, depth, civ3_window_dismiss, globals::right_click_menu);
	if (!(the_game(c).flags() & allows_space_race)) return;
	rc::wr32(c.mem, f + Ship::kept_key, 0);
	method_at(c, depth, civ3_spaceship_screen_load, f);
	rc::wr8(c.mem, f + Ship::locked, locked);
	call_at(c, depth, civ3_play_sound_effect, {door_sound});
	const auto ticks = [&] { return import_at(c, depth, imports::timeGetTime) >> 5; };
	rc::wr32(c.mem, f + Ship::tick, ticks());
	for (uint32_t k = 0; k < 10; ++k) {
		rc::wr32(c.mem, f + Ship::started + 4 * k, 0);
		rc::wr32(c.mem, f + Ship::state + 4 * k, 0);
		rc::wr32(c.mem, f + Ship::alpha + 4 * k, 0);
	}
	method_at(c, depth, civ3_spaceship_screen_fill, f);
	method_at(c, depth, civ3_spaceship_screen_mark_hot_spots, f);
	// Shown where its art loaded, unless all its parts are built and it was
	// not opened locked.
	if (!rc::rd8(c.mem, f + Ship::loaded) || (!locked && (rc::rd32(c.mem, f + Ship::built) & all_parts) == all_parts)) {
		method_at(c, depth, civ3_spaceship_screen_close, f);
		return;
	}
	method_at(c, depth, civ3_window_open, f, {0});
	call_at(c, depth, civ3_window_show, {f});
	// Its own loop until a click or a key closes it, refreshed each 32 ms.
	rc::wr8(c.mem, f + Ship::closing, 0);
	do {
		if (ticks() > rc::rd32(c.mem, f + Ship::tick)) {
			rc::wr32(c.mem, f + Ship::tick, ticks());
			virtual_at(c, depth, f, Window::refresh);
		}
		call_at(c, depth, civ3_mp_poll);
		call_at(c, depth, civ3_pump_mouse);
		call_at(c, depth, civ3_pump_keyboard);
	} while (!rc::rd8(c.mem, f + Ship::closing));
	call_at(c, depth, civ3_window_show, {globals::main_screen});
	method_at(c, depth, civ3_spaceship_screen_close, f);
	rc::wr8(c.mem, globals::map_redraw, 1);
	// The key that closed it, for the main screen.
	if (const uint32_t key = rc::rd32(c.mem, f + Ship::kept_key)) {
		const uint32_t window = virtual_at(c, depth, rc::rd32(c.mem, globals::jgl), jgl_object::window);
		import_at(c, depth, imports::PostMessageA, {window, 0x100, key, 0});
		rc::wr32(c.mem, f + Ship::kept_key, 0);
	}
}

// Its art and hot spots let go, with the door's sound unless all its parts
// are built.
void spaceship_screen_close(rc::Cpu& c, Form self) {
	constexpr uint32_t depth = 0xc;
	const uint32_t f = self.addr;
	if ((rc::rd32(c.mem, f + Ship::built) & all_parts) != all_parts) call_at(c, depth, civ3_play_sound_effect, {door_sound});
	method_at(c, depth, civ3_surface_release, f + Ship::hot_spots);
	method_at(c, depth, civ3_sprite_release, f + Ship::background);
	for (uint32_t k = 0; k < 17; ++k) method_at(c, depth, civ3_sprite_release, f + Ship::parts + Sprite::size * k);
	method_at(c, depth, civ3_sprite_release, f + Ship::bar);
	for (uint32_t k = 0; k < 3; ++k) {
		method_at(c, depth, civ3_sprite_release, f + Ship::launch_sprites + Sprite::size * k);
		method_at(c, depth, civ3_sprite_release, f + Ship::launched_sprites + Sprite::size * k);
		method_at(c, depth, civ3_sprite_release, f + Ship::info_sprites + Sprite::size * k);
	}
	call_method(c, civ3_form_reset, f);
}

// Its art loaded, where the scenario's space race is the game's (its ten
// parts, one of each; else not loaded): its window made the screen's size,
// its hot spots' surface (8 bits a pixel) cleared to none, its fonts (14
// plain and underlined), its surface's text style, no part built or building
// (the city, slot and progress of each cleared), the part each building
// builds; then from art\Spaceship its background, its 17 parts' pictures,
// the progress bar, the launch button's six (three each of launch and
// launched) and the info buttons' three. Its loaded flag is set first and
// cleared where the race is not the game's. A picture's size is its jgl
// surface's (its height asked first), none without one. The surface the
// pictures are read into is a local 0x2c4 below the entry esp, and the
// window's rectangle 0x2d4, as the original's.
void spaceship_screen_load(rc::Cpu& c, Form self) {
	constexpr uint32_t outer = 0x2dc, depth = 0x2e4;
	const uint32_t f = self.addr, surface = c.esp - 0x2c4, rect = c.esp - 0x2d4;
	method_at(c, outer, civ3_surface_construct, surface);
	const uint32_t sw = rc::rd32(c.mem, globals::screen_width), sh = rc::rd32(c.mem, globals::screen_height);
	rc::wr32(c.mem, rect + 8, sw);
	rc::wr32(c.mem, rect + 12, sh);
	rc::wr8(c.mem, f + Ship::loaded, 1);
	rc::wr32(c.mem, rect, 0);
	rc::wr32(c.mem, rect + 4, 0);
	const auto race = [&] {
		if (Field<int32_t>(c.mem, globals::scenario_spaceship_part_count) != 10) return false;
		const uint32_t counts = rc::rd32(c.mem, globals::scenario_spaceship_parts);
		for (uint32_t k = 0; k < 10; ++k)
			if (rc::rd32(c.mem, counts + 4 * k) != 1) return false;
		return true;
	};
	if (!race()) {
		rc::wr8(c.mem, f + Ship::loaded, 0);
		method_at(c, outer, civ3_surface_destruct, surface);
		return;
	}
	if (method_at(c, outer, civ3_window_set_rect, f, {rect, 0, 0, 0, 0, 0})) {
		method_at(c, outer, civ3_surface_destruct, surface);
		return;
	}
	rc::wr32(c.mem, f + Ship::hover, 0xffffffffu);
	const uint32_t spots = f + Ship::hot_spots;
	method_at(c, depth, civ3_surface_init, spots, {sw, sh, 8, 1, 0, 0});
	method_at(c, depth, civ3_surface_fill, spots, {0, 0, sw, sh, u32(no_spot)});
	rc::wr32(c.mem, f + Ship::font, call_at(c, depth, civ3_font_get, {0xe, 0, 0}));
	rc::wr32(c.mem, f + Ship::underlined_font, call_at(c, depth + 0xc, civ3_font_get, {0xe, 4, 0}));
	virtual_at(c, depth, rc::rd32(c.mem, globals::jgl), jgl_object::is_rgb565);
	method_at(c, depth, civ3_surface_set_style_brackets, f + Form::surface_at, {0x8000001f, 0xffffffffu, 2, 2});
	rc::wr32(c.mem, f + Ship::built, 0);
	for (uint32_t k = 0; k < 10; ++k) {
		rc::wr32(c.mem, f + Ship::progress + 4 * k, 0);
		rc::wr32(c.mem, f + Ship::city + 4 * k, 0xffffffffu);
		rc::wr32(c.mem, f + Ship::building + 4 * k, 0xffffffffu);
	}
	for (int32_t b = 0; b < Field<int32_t>(c.mem, globals::scenario_building_count); ++b) {
		const int32_t part = static_cast<int32_t>(rc::rd32(c.mem, rc::rd32(c.mem, globals::scenario_buildings) + 0x110 * u32(b) + building_part));
		if (part != -1) rc::wr32(c.mem, f + Ship::building + 4 * u32(part), u32(b));
	}
	method_at(c, depth, civ3_surface_init, surface, {sw, sh, 0, 1, 0, 0});
	const auto read = [&](uint32_t path) {
		const uint32_t file = method_at(c, depth, civ3_scenario_resolve, globals::scenario, {path, 1});
		method_at(c, depth, civ3_pcx_read, surface, {file, 0, 0, 0x100, 1});
	};
	// The whole picture into `sprite`, of its jgl surface's size.
	const auto whole = [&](uint32_t sprite) {
		const Surface s(c, surface);
		uint32_t width = 0, height = 0;
		if (s.jgl_surface()) {
			height = virtual_at(c, depth, s.jgl_surface(), jgl_surface::height);
			if (s.jgl_surface()) width = virtual_at(c, depth, s.jgl_surface(), jgl_surface::width);
		}
		method_at(c, depth, civ3_sprite_copy_surface, sprite, {surface, 0, 0, width, height, 1, 1});
	};
	const auto cut = [&](uint32_t sprite, uint32_t x, uint32_t y, uint32_t w, uint32_t h) {
		method_at(c, depth, civ3_sprite_copy_surface, sprite, {surface, x, y, w, h, 1, 1});
	};
	read(globals::str_ship_background);
	whole(f + Ship::background);
	for (uint32_t k = 0; k < 17; ++k) {
		read(rc::rd32(c.mem, globals::spaceship_part_files + 4 * k));
		whole(f + Ship::parts + Sprite::size * k);
	}
	read(globals::str_ship_progress_bar);
	whole(f + Ship::bar);
	read(globals::str_ship_launch_button);
	for (uint32_t k = 0; k < 3; ++k) cut(f + Ship::launched_sprites + Sprite::size * k, 1, 1 + 0x44 * k, 0x97, 0x43);
	for (uint32_t k = 0; k < 3; ++k) cut(f + Ship::launch_sprites + Sprite::size * k, 0x99, 1 + 0x44 * k, 0x97, 0x43);
	read(globals::str_ship_big_brother);
	cut(f + Ship::info_sprites, 1, 1, 0x20, 0x20);
	cut(f + Ship::info_sprites + Sprite::size, 0x21, 1, 0x20, 0x20);
	cut(f + Ship::info_sprites + 2 * Sprite::size, 0x40, 1, 0x20, 0x20);
	method_at(c, depth, civ3_surface_release, surface);
	method_at(c, depth, civ3_surface_destruct, surface);
}

// The hot spots' map marked: the surface cleared to none, then each part's
// pixels (of the art's 17, but the 12th and 13th, whose bits are a part's
// one) keyed with the part's index where it is not built and its building
// needs no tech or one the screen's player has; then the launch button's
// area, the close box (where not all ten parts are built) and the info
// button's, at their places on the art, which is centred on the screen.
void spaceship_screen_mark_hot_spots(rc::Cpu& c, Form self) {
	constexpr uint32_t depth = 0x1c, player_size = 0x20e4, building_size = 0x110;
	const uint32_t f = self.addr, spots = f + Ship::hot_spots;
	const int32_t sw = Field<int32_t>(c.mem, globals::screen_width), sh = Field<int32_t>(c.mem, globals::screen_height);
	const int32_t x = sw / 2 - Field<int32_t>(c.mem, f + Ship::background + 0x18) / 2;
	const int32_t y = sh / 2 - Field<int32_t>(c.mem, f + Ship::background + 0x1c) / 2;
	method_at(c, depth, civ3_surface_fill, spots, {0, 0, u32(sw), u32(sh), u32(no_spot)});
	for (uint32_t k = 0; k < 17; ++k) {
		const uint32_t bit = part_bits[k];
		if (!bit || (bit & (bit - 1)) || !((1u << k) & 0x1cfffu)) continue;
		int32_t index = -1;
		for (int32_t v = static_cast<int32_t>(bit); v; v >>= 1) ++index;
		if (rc::rd32(c.mem, f + Ship::built) & bit) continue;
		const uint32_t building = rc::rd32(c.mem, f + Ship::building + 4 * u32(index));
		const int32_t tech = static_cast<int32_t>(
			rc::rd32(c.mem, rc::rd32(c.mem, globals::scenario_buildings) + building * building_size + building_tech));
		if (tech != -1) {
			const uint32_t screen = rc::rd32(c.mem, globals::screen_player);
			if (!static_cast<uint8_t>(method_at(c, depth, civ3_player_has_tech, globals::players + screen * player_size, {u32(tech)})))
				continue;
		}
		method_at(c, depth, civ3_sprite_draw_keyed, f + Ship::parts + Sprite::size * k, {spots, u32(x), u32(y), u32(index), 0});
	}
	method_at(c, depth, civ3_surface_fill, spots, {u32(x + 0x30f), u32(y + 0x1d5), 0x97, 0x43, u32(launch_spot)});
	if ((rc::rd32(c.mem, f + Ship::built) & all_parts) != all_parts)
		method_at(c, depth, civ3_sprite_draw_keyed, globals::exit_box_sprite, {spots, u32(x + 0x3b8), u32(y + 0x2ce), u32(close_spot), 0});
	method_at(c, depth, civ3_surface_fill, spots, {u32(x + 0x319), u32(y + 0x171), 0x97, 0x34, u32(info_spot)});
}

// The parts the screen's player has, and for the others the city of its
// that builds each: the one whose order it is, with its progress, else the
// last whose queue holds it, with its place there.
void spaceship_screen_fill(rc::Cpu& c, Form self) {
	constexpr uint32_t depth = 0x1c;
	const uint32_t f = self.addr;
	const uint32_t me = rc::rd32(c.mem, globals::screen_player);
	const Player p = player(c, me);
	// The scenario may have fewer kinds of part than the screen's ten: the
	// original reads on past the player's array into the heap, where the
	// rewrite takes them as not built (docs/re/departures.md, "The spaceship
	// screen's parts past the scenario's"). With none the array is null, which
	// both fault on.
	const int32_t kinds = Field<int32_t>(c.mem, globals::scenario_spaceship_part_count);
	rc::wr32(c.mem, f + Ship::built, 0);
	for (uint32_t k = 0; k < 10; ++k) {
		const bool has = (static_cast<int32_t>(k) < kinds || kinds == 0) && p.spaceship_parts()[k] >= 1;
		if (has) rc::wr32(c.mem, f + Ship::built, rc::rd32(c.mem, f + Ship::built) | 1u << k);
		Field<float>(c.mem, f + Ship::progress + 4 * k).set(has ? 1.0f : 0.0f);
		rc::wr32(c.mem, f + Ship::city + 4 * k, u32(-1));
		rc::wr32(c.mem, f + Ship::slot + 4 * k, u32(-1));
	}
	const IdList list = the_city_list(c);
	const auto part_of = [&](int32_t building) { return i32(c, building_of(c, building) + building_part); };
	for (int32_t id = 0; id <= list.last(); ++id) {
		const uint32_t at = list.object(id);
		if (!at) continue;
		const City city(c, at);
		if (city.owner() != me) continue;
		if (city.order().type() == City::improvement) {
			if (const int32_t part = part_of(city.order().id()); part != -1) {
				const float shields = static_cast<float>(static_cast<int32_t>(method_at(c, depth, civ3_city_shields_toward_order, at)));
				const int32_t cost = static_cast<int32_t>(method_at(c, depth, civ3_city_order_cost, at));
				rc::wr32(c.mem, f + Ship::city + 4 * u32(part), u32(id));
				rc::wr32(c.mem, f + Ship::slot + 4 * u32(part), 0);
				Field<float>(c.mem, f + Ship::progress + 4 * u32(part))
				    .set(static_cast<float>(static_cast<double>(shields) / static_cast<double>(cost)));
			}
		}
		for (int32_t k = 0; k < city.queue_count(); ++k) {
			const CityOrder queued = city.queue()[u32(k)];
			if (queued.type() != City::improvement) continue;
			if (const int32_t part = part_of(queued.id()); part != -1) {
				rc::wr32(c.mem, f + Ship::city + 4 * u32(part), u32(id));
				rc::wr32(c.mem, f + Ship::slot + 4 * u32(part), u32(k + 1));
			}
		}
	}
}

void spaceship_screen_right_click(rc::Cpu& c, Form self, int32_t x, int32_t y) {
	const uint32_t f = self.addr;
	const int32_t spot = static_cast<int32_t>(call_method(c, civ3_surface_get_pixel, f + Ship::hot_spots, {u32(x), u32(y)}));
	if (spot == info_spot) {
		call_method(c, civ3_civilopedia_open, globals::civilopedia, {globals::str_gcon_spaceship, 1});
		return;
	}
	if (spot >= Field<int32_t>(c.mem, globals::scenario_building_count).get()) return;
	const uint32_t entry = call_method(c, civ3_civilopedia_link, globals::civilopedia,
	                                   {rc::rd32(c.mem, f + Ship::building + 4 * u32(spot)), part_page});
	call_method(c, civ3_civilopedia_show_entry, globals::civilopedia, {entry, 1});
}

void spaceship_screen_button(rc::Cpu& c, Form self, int32_t id) {
	const uint32_t f = self.addr;
	switch (id) {
	case info_spot:
		direct<spaceship_screen_parts_popup>(c, self);
		return;
	case close_spot:
		rc::wr8(c.mem, f + Ship::closing, 1);
		return;
	case launch_spot:
		if ((rc::rd32(c.mem, f + Ship::built) & all_parts) == all_parts) {
			play_if_sounds(c, globals::str_spacelaunch);
			call(c, civ3_play_sound_effect, {0x23});
			rc::wr8(c.mem, f + Ship::closing, 1);
		} else {
			play_if_sounds(c, globals::str_spacebuzzer);
			call(c, civ3_play_sound_effect, {0x25});
		}
		return;
	default:
		call(c, civ3_play_sound_effect, {0x24});
	}
}

void spaceship_screen_parts_popup(rc::Cpu& c, Form) {
	const uint32_t popup = call(c, civ3_get_popup_form);
	call_method(c, civ3_popup_clear_choices, popup, {0, 0});
	call_method(c, civ3_popup_set_title, popup, {label(c, 0x72c)});
	rc::wr8(c.mem, globals::temp_str, 0);
	{
		const uint32_t d = label(c, 0x718), e = label(c, 0x728), g = label(c, 0x724), h = label(c, 0x71c);
		civ3::crt::format(c, globals::temp_str, globals::str_spaceship_parts_head,
			civ3::crt::string_arg(c, h),
			civ3::crt::string_arg(c, g),
			civ3::crt::string_arg(c, e),
			civ3::crt::string_arg(c, d));
	}
	call_method(c, civ3_popup_add_text, popup, {globals::temp_str, 0});
	const auto part_count = [&] { return Field<int32_t>(c.mem, globals::scenario_spaceship_part_count).get(); };
	int32_t needed = 0;
	const uint32_t needs = rc::rd32(c.mem, globals::scenario_spaceship_parts);
	for (int32_t k = 0; k < part_count(); ++k) needed = static_cast<int32_t>(u32(needed) + rc::rd32(c.mem, needs + 4 * u32(k)));
	// Every other player in the game but the first, the barbarians: what it has
	// of the parts where the screen's player has a spy with it, else its name.
	for (int32_t p = 1; p < 32; ++p) {
		const Player who = player(c, u32(p));
		const int32_t me = i32(c, globals::screen_player);
		if (!(the_game(c).player_bits() & (1u << (who.id() & 31))) || me == p) continue;
		if (player(c, u32(me)).spy()[u32(p)]) {
			int32_t has = 0;
			const uint32_t parts = rc::rd32(c.mem, who.addr + 0x15fc);
			for (int32_t k = 0; k < part_count(); ++k) has += static_cast<int16_t>(rc::rd16(c.mem, parts + 2 * u32(k)));
			int32_t building_parts = 0;
			const IdList list = the_city_list(c);
			for (int32_t id = 0; id <= list.last(); ++id) {
				const uint32_t at = list.object(id);
				if (!at) continue;
				const City city(c, at);
				if (city.owner() != u32(p) || city.order().type() != 1) continue;
				if (i32(c, building_of(c, city.order().id()) + building_part) != -1) ++building_parts;
			}
			const uint32_t name = call_method(c, civ3_player_civ_formal_name, who.addr);
			civ3::crt::format(c, globals::temp_str, globals::str_spaceship_parts_line,
				civ3::crt::string_arg(c, name),
				static_cast<int32_t>(u32(has)),
				static_cast<int32_t>(u32(building_parts)),
				static_cast<int32_t>(u32(needed)));
		} else {
			rc::wr8(c.mem, globals::temp_str, 0);
			const uint32_t noun = call_method(c, civ3_player_civ_noun, who.addr);
			civ3::crt::format(c, globals::temp_str, globals::str_spaceship_parts_unknown,
				civ3::crt::string_arg(c, label(c, 0x714)),
				civ3::crt::string_arg(c, noun));
		}
		call_method(c, civ3_popup_add_text, popup, {globals::temp_str, 0});
	}
	call_method(c, civ3_popup_show, popup, {0, 0});
}

// Its form, its hot spots' surface, its background's and its progress
// bar's sprites, its 17 parts' pictures, the launch button's six (three
// each of launch and launched, one array) and the info buttons' three, and
// its vtables.
namespace {
constexpr uint32_t part_pictures = 17, launch_pictures = 6, info_pictures = 3;
void construct_sprites(rc::Cpu& c, uint32_t at, uint32_t n) {
	direct<crt::eh_vector_constructor_iterator>(c, gaddr<void>(at), Sprite::size, n, entries::sprite_construct,
	                                            entries::sprite_destruct);
}
void destruct_sprites(rc::Cpu& c, uint32_t at, uint32_t n) {
	direct<crt::eh_vector_destructor_iterator>(c, gaddr<void>(at), Sprite::size, n, entries::sprite_destruct);
}
} // namespace
Form spaceship_screen_construct(rc::Cpu& c, Form self) {
	const uint32_t a = self.addr;
	call_method(c, civ3_form_construct, a);
	call_method(c, civ3_surface_construct, a + Ship::hot_spots);
	construct_sprite(c, a + Ship::background);
	construct_sprites(c, a + Ship::parts, part_pictures);
	construct_sprite(c, a + Ship::bar);
	construct_sprites(c, a + Ship::launch_sprites, launch_pictures);
	construct_sprites(c, a + Ship::info_sprites, info_pictures);
	set_form_vtables(c, a, globals::spaceship_screen_vtable, globals::spaceship_screen_part_vtable);
	return self;
}
void spaceship_screen_destruct(rc::Cpu& c, Form self) {
	const uint32_t a = self.addr;
	destruct_sprites(c, a + Ship::info_sprites, info_pictures);
	destruct_sprites(c, a + Ship::launch_sprites, launch_pictures);
	destruct_sprite(c, a + Ship::bar);
	destruct_sprites(c, a + Ship::parts, part_pictures);
	destruct_sprite(c, a + Ship::background);
	call_method(c, civ3_surface_destruct, a + Ship::hot_spots);
	call_method(c, civ3_form_destruct, a);
}

uint32_t spaceship_screen_delete(rc::Cpu& c, Form self, uint32_t flags) {
	direct<spaceship_screen_destruct>(c, self);
	if (flags & 1) direct<crt::operator_delete>(c, gaddr<void>(self.addr));
	return self.addr;
}

uint32_t spaceship_screen_part_delete(rc::Cpu& c, uint32_t surface, uint32_t flags) {
	return spaceship_screen_delete(c, Form(c, surface - Form::surface_at), flags);
}

void mp_send_spaceship_choice(rc::Cpu& c, uint32_t self, int32_t city, int32_t from, int32_t slot, int32_t building, int32_t choice) {
	// The message, in the original's frame: its head, made for its kind and
	// size, and these fields. Its kind is none of the few that go out in any
	// state of the connection.
	constexpr uint32_t depth = 0x48;
	const uint32_t message = c.esp - depth;
	method_at(c, depth, civ3_mp_message_make, message, {0x65, 0x48, 0, 0});
	const std::array<int32_t, 6> fields = {city, from, slot, building, choice, i32(c, globals::screen_player)};
	for (uint32_t k = 0; k < fields.size(); ++k) rc::wr32(c.mem, message + 0x30 + 4 * k, u32(fields[k]));
	if (i32(c, self + 0x2060) > 2) call_at(c, depth, civ3_mp_message_send, {0, message, 8});
}

} // namespace civ3::ui

CIV3_ADAPTER(spaceship_screen_update, civ3::ui::spaceship_screen_update);
CIV3_ADAPTER(spaceship_screen_close, civ3::ui::spaceship_screen_close);
CIV3_ADAPTER(spaceship_screen_fill, civ3::ui::spaceship_screen_fill);
CIV3_ADAPTER(spaceship_screen_mark_hot_spots, civ3::ui::spaceship_screen_mark_hot_spots);
CIV3_ADAPTER(spaceship_screen_load, civ3::ui::spaceship_screen_load);
CIV3_ADAPTER(spaceship_screen_animate, civ3::ui::spaceship_screen_animate);
CIV3_ADAPTER(spaceship_screen_draw, civ3::ui::spaceship_screen_draw);
CIV3_ADAPTER(spaceship_screen_mouse_move, civ3::ui::spaceship_screen_mouse_move);
CIV3_ADAPTER(spaceship_screen_key, civ3::ui::spaceship_screen_key);
CIV3_ADAPTER(spaceship_screen_open_page, civ3::ui::spaceship_screen_open_page);
CIV3_ADAPTER(spaceship_screen_show_entry, civ3::ui::spaceship_screen_show_entry);
CIV3_ADAPTER(spaceship_screen_click, civ3::ui::spaceship_screen_click);
CIV3_ADAPTER(spaceship_screen_right_click, civ3::ui::spaceship_screen_right_click);
CIV3_ADAPTER(spaceship_screen_button, civ3::ui::spaceship_screen_button);
CIV3_ADAPTER(spaceship_screen_parts_popup, civ3::ui::spaceship_screen_parts_popup);
CIV3_ADAPTER(spaceship_screen_construct, civ3::ui::spaceship_screen_construct);
CIV3_ADAPTER(spaceship_screen_destruct, civ3::ui::spaceship_screen_destruct);
CIV3_ADAPTER(spaceship_screen_delete, civ3::ui::spaceship_screen_delete);
CIV3_ADAPTER(spaceship_screen_part_delete, civ3::ui::spaceship_screen_part_delete);
CIV3_ADAPTER(mp_send_spaceship_choice, civ3::ui::mp_send_spaceship_choice);
