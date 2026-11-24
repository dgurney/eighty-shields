// The spaceship screen (civ3/include/civ3/ui/advisor_spaceship.h).

#include "civ3/engine/window_graphics.h"
#include "civ3/ui/native/ui_styles.h"
#include "civ3/engine/native/startup.h"
#include "civ3/ui/image_strings.h"
#include "civ3/net/mp_object.h"
#include "civ3/net/received.h"
#include "civ3/ui/animator.h"
#include "civ3/guest/bytes.h"
#include "civ3/guest/code.h"
#include "civ3/guest/frame.h"
#include "civ3/engine/native/drawing.h"
#include "civ3/engine/native/feedback.h"
#include "civ3/engine/native/text_alignment.h"
#include "civ3/engine/native/text_markup.h"
#include "civ3/engine/native/snippets.h"
#include "civ3/engine/native/surface.h"
#include "civ3/engine/native/surface_drawing.h"
#include "civ3/engine/native/text_fields.h"
#include "civ3/game/audio.h"
#include "civ3/engine/files.h"
#include "civ3/engine/native/form.h"
#include "civ3/engine/native/message_pump.h"
#include "civ3/engine/native/sprites.h"
#include "civ3/engine/native/window_helpers.h"
#include "civ3/engine/native/window_create.h"
#include "civ3/net/multiplayer.h"
#include "civ3/game/labels.h"
#include "civ3/ui/main_screen.h"
#include "civ3/game/scenario.h"
#include "civ3/game/paths.h"
#include "civ3/ui/civilopedia.h"
#include "civ3/ui/context_menu.h"
#include "civ3/ui/front_end.h"
#include "civ3/ui/native/popup_setters.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/popup.h"
#include "civ3/ui/regions.h"
#include "civ3/source_literals.h"
#include "civ3/ui/source_literals.h"
#include "civ3/guest/override.h"

namespace {
namespace source_literals {

CIV3_STRING(str_gcon_spaceship, "GCON_Spaceship");
CIV3_STRING(str_ship_background, "art\\Spaceship\\SHIPbackground.pcx");
CIV3_STRING(str_ship_big_brother, "art\\spaceship\\bigbrother.pcx");
CIV3_STRING(str_ship_launch_button, "art\\Spaceship\\launchbutton.pcx");
CIV3_STRING(str_ship_progress_bar, "art\\Spaceship\\progressbar.pcx");
CIV3_STRING(str_spacebuzzer, "spacebuzzer");
CIV3_STRING(str_spacelaunch, "spacelaunch");
CIV3_STRING(str_spaceship_city_turns, "%s (%d(%d) %s)");
CIV3_STRING(str_spaceship_needs, "%s $LINK<%s=%d>.");
CIV3_STRING(str_spaceship_parts_head, "^%s -- %s(%s)/%s");
CIV3_STRING(str_spaceship_parts_line, "^%s -- %d(%d)/%d");
CIV3_STRING(str_spaceship_parts_unknown, "%s %s.");
CIV3_STRING(str_spaceship_queued, "%s (%s %d)");
CIV3_STRING(str_spaceship_turns, "%s (%d %s)");
CIV3_STRING(str_spaceship_unbuilt, ">%s");
CIV3_STRING(str_ssview_switch_prod, "SSVIEW_SWITCH_PROD");

} // namespace source_literals
} // namespace

#include "platform/timer.h"
#include "civ3/net/layer.h"
#include "civ3/net/poll.h"
#include "civ3/crt/format.h"
#include "civ3/ui/advisor_spaceship.h"

#include <array>
#include <cstring>

#include "civ3/crt/runtime.h"
#include "civ3/crt/strings.h"
#include "civ3/game/biq/building.h"
#include "civ3/game/city.h"
#include "civ3/game/game.h"
#include "civ3/net/message.h"
#include "civ3/game/player.h"
#include "civ3/ui/screen_lifetimes.h"


namespace civ3::ui {

namespace {

struct SpaceshipLayout {
	embed<Form> form;
	embed<Surface> hot_spots;
	gaddr<DrawingFont> font, underlined_font;
	embed<Sprite> background, parts[17], bar;
	embed<Sprite> launch_sprites[3], launched_sprites[3], info_sprites[3];
	uint32_t tick, started[10];
	int32_t state[10];
	float alpha[10];
	uint32_t color[10], kept_key;
	int32_t hover;
	uint32_t built;
	int32_t building[10], city[10], slot[10];
	float progress[10];
	uint8_t loaded, closing, animating, locked;
};
static_assert(offsetof(SpaceshipLayout, hot_spots) == 0x574);
static_assert(offsetof(SpaceshipLayout, font) == 0x82c);
static_assert(offsetof(SpaceshipLayout, underlined_font) == 0x830);
static_assert(offsetof(SpaceshipLayout, background) == 0x834);
static_assert(offsetof(SpaceshipLayout, parts) == 0x860);
static_assert(offsetof(SpaceshipLayout, bar) == 0xb4c);
static_assert(offsetof(SpaceshipLayout, launch_sprites) == 0xb78);
static_assert(offsetof(SpaceshipLayout, launched_sprites) == 0xbfc);
static_assert(offsetof(SpaceshipLayout, info_sprites) == 0xc80);
static_assert(offsetof(SpaceshipLayout, tick) == 0xd04);
static_assert(offsetof(SpaceshipLayout, started) == 0xd08);
static_assert(offsetof(SpaceshipLayout, state) == 0xd30);
static_assert(offsetof(SpaceshipLayout, alpha) == 0xd58);
static_assert(offsetof(SpaceshipLayout, color) == 0xd80);
static_assert(offsetof(SpaceshipLayout, kept_key) == 0xda8);
static_assert(offsetof(SpaceshipLayout, hover) == 0xdac);
static_assert(offsetof(SpaceshipLayout, built) == 0xdb0);
static_assert(offsetof(SpaceshipLayout, building) == 0xdb4);
static_assert(offsetof(SpaceshipLayout, city) == 0xddc);
static_assert(offsetof(SpaceshipLayout, slot) == 0xe04);
static_assert(offsetof(SpaceshipLayout, progress) == 0xe2c);
static_assert(offsetof(SpaceshipLayout, loaded) == 0xe54);
static_assert(offsetof(SpaceshipLayout, closing) == 0xe55);
static_assert(offsetof(SpaceshipLayout, animating) == 0xe56);
static_assert(offsetof(SpaceshipLayout, locked) == 0xe57);

struct Spaceship : View<Spaceship, SpaceshipLayout> {
	using View::View;
	CIV3_FIELDS(form, hot_spots, font, underlined_font, background, parts, bar, launch_sprites, launched_sprites,
	            info_sprites, tick, started, state, alpha, color, kept_key, hover, built, building, city, slot,
	            progress, loaded, closing, animating, locked)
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

CIV3_GLOBAL(ship_colours, spaceship_colors, int32_t[6]);
CIV3_GLOBAL(ship_exit_box, exit_box_sprite, Sprite);
CIV3_GLOBAL(city_cursor_sprite, city_cursor, Sprite);
CIV3_GLOBAL(city_cursor_hot_x, city_cursor_x, int32_t);
CIV3_GLOBAL(city_cursor_hot_y, city_cursor_y, int32_t);

constexpr uint32_t city_name = 0x1e0;

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

// A colour of the drawing's. Its colours are RGB555's: the originals ask
// jgl's IsRGB565 (slot 0xb4) for each, which answers 0
// (jgl/include/jgl/surface.h, SurfaceFormat).
uint32_t pixel(uint32_t r, uint32_t g, uint32_t b) {
	r &= 0xff;
	g &= 0xff;
	b &= 0xff;
	return 0x80000000u | (r >> 3) << 10 | (g >> 3) << 5 | b >> 3;
}

uint32_t label(rc::Cpu& c, uint32_t at) {
	return civ3::direct<civ3::engine::text_buffer_check_ptr>(c, civ3::StringPool(c, civ3::the_text_buffer(c).addr),
		civ3::text_labels(c)[at / sizeof(uint32_t)].get()).addr;
}

biq::Building building_of(rc::Cpu& c, int32_t b) { return the_scenario(c).buildings()[u32(b)]; }

uint32_t length_of(rc::Cpu& c, uint32_t text) { return static_cast<uint32_t>(Bytes(c, text).str().size()); }

void append(rc::Cpu& c, uint32_t text) { Bytes(c, temp_str(c).addr).strcat(Bytes(c, text)); }

void set_style(rc::Cpu& c, uint32_t surface, uint32_t color) {
	civ3::direct<civ3::engine::surface_set_style0>(c, civ3::Surface(c, surface), color, u32(-1), 2, 2);
}

void draw_at(rc::Cpu& c, uint32_t surface, uint32_t sprite, int32_t x, int32_t y) {
	civ3::direct<civ3::engine::sprite_draw>(c, civ3::Sprite(c, sprite), civ3::Surface(c, surface), u32(x), u32(y),
		civ3::Palette(c, 0));
}

void draw_centered(rc::Cpu& c, uint32_t surface, uint32_t text, int32_t x, int32_t y) {
	direct<engine::surface_draw_text_centered_at>(c, Surface(c, surface), gaddr<const char>(text), u32(x), u32(y), static_cast<int32_t>(length_of(c, text)));
}

void draw_left(rc::Cpu& c, uint32_t surface, uint32_t text, int32_t x, int32_t y) {
	direct<engine::surface_draw_text>(c, Surface(c, surface), gaddr<const char>(text), u32(x), u32(y), static_cast<int32_t>(length_of(c, text)));
}

// "$LINK<name=entry>" onto the game's temporary string.
void append_link(rc::Cpu& c, uint32_t name) {
	civ3::temp_str(c).bytes()[0] = 0;
	append(c, ::civ3::source_literals::str_link_open.ptr().addr);
	append(c, name);
}

void append_link_end(rc::Cpu& c, int32_t entry) {
	append(c, ::civ3::source_literals::str_link_equals.ptr().addr);
	crt::write_decimal(c, civ3::temp_str(c).addr + length_of(c, civ3::temp_str(c).addr), entry);
	append(c, ::civ3::source_literals::str_link_close.ptr().addr);
}

void play_if_sounds(rc::Cpu& c, uint32_t name) {
	if (direct<engine::feedback_on>(c)) direct<engine::feedback_play>(c, gaddr<const char>(name));
}

// The part's city gives up the part, its order to the next of its queue or
// else its AI's, or the queue's place it held.
void take_from_city(rc::Cpu& c, uint32_t self, int32_t part) {
	const Spaceship ship(c, self);
	const int32_t held = ship.city()[u32(part)].get();
	if (held == -1) return;
	const uint32_t city = the_city_list(c).object(held);
	const int32_t slot = ship.slot()[u32(part)].get();
	if (slot == 0) {
		if (!civ3::direct<civ3::cities::next_in_queue>(c, civ3::City(c, city))) City(c, city).ai_set_production(c, 0);
	} else {
		civ3::direct<civ3::cities::queue_set>(c, civ3::City(c, city), 1,
			static_cast<int32_t>(ship.building()[u32(part)].get()), slot - 1, 0);
	}
}

} // namespace

void spaceship_screen_animate(rc::Cpu& c, Form self) {
	const Spaceship ship(c, self.addr);
	const int32_t hover = ship.hover().get();
	for (uint32_t k = 0; k < 10; ++k) {
		const Field<float> alpha = ship.alpha()[k];
		const Field<uint32_t> color = ship.color()[k];
		const Field<int32_t> state = ship.state()[k];
		const bool ready = (ship.built().get() >> k & 1) || ship.city()[k].get() != -1;
		const uint32_t base = ready ? 3 : 0;
		const int32_t r = ship_colours(c)[base], g = ship_colours(c)[base + 1], b = ship_colours(c)[base + 2];
		const uint32_t lit_r = ready ? 0xe8 : 0x44, lit_g = ready ? 0x65 : 0x8c, lit_b = ready ? 0x22 : 0xcb;
		const float progress = ship.progress()[k].get();
		alpha.bits() = ship.progress()[k].bits();
		// The glow on top of it: to full under the mouse.
		float glow = static_cast<float>(static_cast<double>(progress) > 0.5 ? 1.0 - static_cast<double>(progress) : 0.5);
		const auto add_glow = [&] {
			alpha.set(static_cast<float>(static_cast<double>(glow) + static_cast<double>(alpha.get())));
		};
		const auto lit = [&] { color.set(pixel(lit_r, lit_g, lit_b)); };
		const auto brightest = [&] {
			add_glow();
			color.set(pixel(u32(r) + lit_r, u32(g) + lit_g, u32(b) + lit_b));
		};
		const auto blend = [&](double share) {
			const uint32_t mix_b = lit_b + static_cast<uint32_t>(civ3::ftol(static_cast<double>(b) * share));
			const uint32_t mix_g = lit_g + static_cast<uint32_t>(civ3::ftol(static_cast<double>(g) * share));
			const uint32_t mix_r = lit_r + static_cast<uint32_t>(civ3::ftol(static_cast<double>(r) * share));
			const uint32_t mixed = pixel(mix_r, mix_g, mix_b);
			add_glow();
			color.set(mixed);
		};
		const int32_t fading = state.get();
		if (fading == 0) {
			if (hover == static_cast<int32_t>(k))
				brightest();
			else
				lit();
			continue;
		}
		const int32_t ticks = static_cast<int32_t>(ship.tick().get() - ship.started()[k].get());
		ship.animating() = 1;
		if (fading == 1) {
			if (ticks > 8) {
				state.set(0);
				brightest();
			} else {
				const double share = static_cast<double>(ticks) * 0.125;
				glow = static_cast<float>(static_cast<double>(glow) * share);
				blend(share);
			}
		} else if (ticks > 0x10) {
			state.set(0);
			lit();
		} else {
			const double share = static_cast<double>(ticks) * 0.0625;
			glow = static_cast<float>(static_cast<double>(glow) - static_cast<double>(glow) * share);
			blend(1.0 - share);
		}
	}
}

void spaceship_screen_draw(rc::Cpu& c, Form self) {
	const Spaceship ship(c, self.addr);
	const uint32_t surface = self.surface().addr;
	const auto spot = [&] { return ship.hover().get(); };
	ship.animating() = 0;
	const int32_t left = (civ3::the_scenario(c).screen_width().get() - 0x400) / 2;
	const int32_t top = (civ3::the_scenario(c).screen_height().get() - 0x300) / 2;
	const auto built = [&] { return ship.built().get(); };
	draw_at(c, surface, ship.background().addr, left, top);
	const uint32_t launch_text = label(c, 0x6ec);
	// The launch button, and its colour, with all parts built; else the
	// button's art with the close button's.
	uint32_t sprite;
	if ((built() & all_parts) == all_parts) {
		set_style(c, surface, 0x80007b81);
		sprite = ship.launched_sprites()[spot() == launch_spot ? 1 : 0].addr;
	} else {
		set_style(c, surface, 0x80002239);
		sprite = ship.launch_sprites()[spot() == launch_spot ? 1 : 0].addr;
		draw_at(c, surface, ship_exit_box(c).addr, left + 0x3b8, top + 0x2ce);
		draw_at(c, surface, close_button_sprites(c)[spot() == close_spot ? 1 : 0].addr, left + 0x3d5, top + 0x2dd);
	}
	draw_at(c, surface, sprite, left + 0x30f, top + 0x1d5);
	if (launch_text) draw_centered(c, surface, launch_text, left + 0x35a, top + 0x1f6 - ship.font()->baseline_height().get() / 2);
	draw_at(c, surface, ship.info_sprites()[spot() == info_spot ? 1 : 0].addr, left + 0x319, top + 0x171);
	civ3::direct<civ3::engine::surface_set_font>(c, civ3::Surface(c, surface),
		*ship.font(), civ3::DrawingFont(c, 0), civ3::DrawingFont(c, 0),
		civ3::DrawingFont(c, 0));
	set_style(c, surface, 0x80002239);
	const int32_t line_height = DrawingFont(c, self.surface().fonts()[0]).baseline_height().get();
	if (const uint32_t info = label(c, 0x72c)) draw_left(c, surface, info, left + 0x341, (0x20 - line_height) / 2 + top + 0x171);
	civ3::direct<civ3::engine::surface_reset_links>(c, civ3::Surface(c, surface));
	direct<spaceship_screen_animate>(c, self);
	// The parts built, whole, and those being built, by their fades. A sprite
	// of no single part reads the place before the first's alpha (the last
	// state), which the original compares as a float.
	for (uint32_t j = 0; j < part_bits.size(); ++j) {
		const uint32_t bits = part_bits[j], part = ship.parts()[j].addr;
		int32_t index = -1;
		if (bits && !(bits & (bits - 1))) {
			for (uint32_t v = bits >> 1; v; v >>= 1) ++index;
			++index;
		}
		if ((bits & built()) == bits) {
			draw_at(c, surface, part, left, top);
		} else {
			const Field<float> alpha = ship.alpha()[u32(index)];
			if (static_cast<double>(alpha.get()) > 0.0)
				civ3::direct<civ3::engine::sprite_draw_tinted>(c, civ3::Sprite(c, part), civ3::Surface(c, surface),
					u32(left), u32(top), alpha.bits().get(), civ3::Palette(c, 0), 0);
		}
	}
	set_style(c, surface, 0x80002239);
	const uint32_t font = ship.font().get();
	civ3::direct<civ3::engine::surface_set_font>(c, civ3::Surface(c, surface), civ3::DrawingFont(c, font),
		civ3::DrawingFont(c, font), civ3::DrawingFont(c, font),
		*ship.underlined_font());
	if (const uint32_t text = label(c, 0x6dc)) draw_centered(c, surface, text, left + 0xf1, top + 0x1ff);
	if (const uint32_t text = label(c, 0x6e4)) draw_centered(c, surface, text, left + 0x2e0, top + 0x4d);
	if (const uint32_t text = label(c, 0x6e0)) draw_centered(c, surface, text, left + 0x2e0, top + 0xff);
	for (uint32_t k = 0; k < 10; ++k) {
		const int32_t row = top + 0xb4 + 0x19 * static_cast<int32_t>(k);
		const int32_t x = left + (k < 4 ? 0xaa : 0x299);
		const int32_t y = k < 4 ? row + 0x164 : k >= 6 ? row - 0xe4 : row;
		const int32_t b = ship.building()[k].get();
		const Field<uint32_t> row_color = ship.color()[k];
		const int32_t tech = building_of(c, b).required_tech().get();
		const Player me = player(c, static_cast<uint32_t>(civ3::the_main_screen(c).screen_player().get()));
		if (tech != -1 && !static_cast<uint8_t>(civ3::direct<civ3::players::has_tech>(c, civ3::Player(c, me.addr),
			tech))) {
			// The tech it needs, with a link to its page.
			const uint32_t entry = static_cast<uint32_t>(civ3::direct<civ3::ui::civilopedia_link>(c,
				civ3::the_civilopedia(c),
				building_of(c, b).required_tech().get(),
				static_cast<int32_t>(tech_page)));
			set_style(c, surface, row_color.get());
			civ3::temp_str(c).bytes()[0] = 0;
			const CivilopediaEntry record = the_civilopedia(c).entry(static_cast<int32_t>(entry));
			civ3::crt::format(c, civ3::temp_str(c).addr, ::source_literals::str_spaceship_needs.ptr().addr,
				civ3::crt::string_arg(c, label(c, 0x6e8)),
				civ3::crt::string_arg(c, record.name().addr),
				static_cast<int32_t>(entry));
			draw_centered(c, surface, civ3::temp_str(c).addr, x + 0x47, y);
			continue;
		}
		uint32_t name = building_of(c, b).name().addr;
		set_style(c, surface, row_color.get());
		// "SS " before a part's name goes.
		const uint32_t prefix_length = length_of(c, label(c, 0x710));
		const Bytes prefix(c, label(c, 0x710)), part_name(c, name);
		if (!std::strncmp(reinterpret_cast<const char*>(prefix.contiguous_data()),
		                  reinterpret_cast<const char*>(part_name.contiguous_data()), prefix_length))
			name += 3;
		direct<engine::surface_draw_text_right>(c, self.surface(), gaddr<const char>(name), u32(x - 0xd), u32(y), static_cast<int32_t>(length_of(c, name)));
		const Field<float> progress = ship.progress()[k];
		const auto fill = [&](int32_t at_x, int32_t at_y, int32_t width, int32_t height, uint32_t color) {
			direct<engine::window_fill_rect>(c, self, u32(at_x), u32(at_y), u32(width), u32(height), color);
		};
		const bool some = static_cast<double>(progress.get()) > 0.0;
		fill(x, y + 2, 0x8e, 8, some ? 0x80006566 : 0x80003190);
		civ3::temp_str(c).bytes()[0] = 0;
		if (!some && ship.city()[k].get() == -1) {
			civ3::crt::format(c, civ3::temp_str(c).addr, ::source_literals::str_spaceship_unbuilt.ptr().addr, civ3::crt::string_arg(c, label(c, 0x6f8)));
			draw_left(c, surface, civ3::temp_str(c).addr, x + 0x9b, y);
			fill(x + 1, y + 3, 0x8c, 6, 0x800018c8);
		} else {
			draw_at(c, surface, ship.bar().addr, x + 1, y + 3);
			if (built() >> k & 1) {
				set_style(c, surface, 0x80000bc3);
				append(c, label(c, 0x6f4));
				draw_left(c, surface, civ3::temp_str(c).addr, x + 0x9b, y);
			} else {
				const int32_t built_by = ship.city()[k].get();
				const uint32_t city = the_city_list(c).object(built_by);
				const int32_t slot = ship.slot()[k].get();
				if (slot != 0) {
					const uint32_t in_queue = label(c, 0x70c);
					civ3::crt::format(c, civ3::temp_str(c).addr, ::source_literals::str_spaceship_queued.ptr().addr,
						civ3::crt::string_arg(c, city + city_name),
						civ3::crt::string_arg(c, in_queue),
						static_cast<int32_t>(u32(slot + 1)));
				} else {
					const uint32_t turns = label(c, 0x370);
					const uint32_t count = static_cast<uint32_t>(civ3::direct<civ3::cities::turns_to_build>(c, civ3::City(c, city), 1, b,
						true));
					civ3::crt::format(c, civ3::temp_str(c).addr, ::source_literals::str_spaceship_turns.ptr().addr,
						civ3::crt::string_arg(c, city + city_name),
						static_cast<int32_t>(count),
						civ3::crt::string_arg(c, turns));
				}
				// The bar from its right end, 140 wide when whole.
				const float share = progress.get();
				const double whole = static_cast<double>(share) < 1.0 ? static_cast<double>(share) : 1.0;
				const int32_t start = x - civ3::ftol(whole * -140.0) + 1;
				fill(start, y + 3, x - start + 0x8d, 6, 0x800018c8);
				draw_left(c, surface, civ3::temp_str(c).addr, x + 0x9b, y);
			}
		}
		// The row's hot spot: the name's, the bar's and the text's.
		const int32_t height = ship.font()->baseline_height().get() + 4;
		const int32_t name_width = static_cast<int32_t>(direct<engine::surface_text_width>(c, self.surface(), gaddr<const char>(name)));
		const int32_t text_width = static_cast<int32_t>(direct<engine::surface_text_width>(c, self.surface(), gaddr<const char>(civ3::temp_str(c).addr)));
		const int32_t width = name_width + text_width + 0xa8;
		const int32_t again = static_cast<int32_t>(direct<engine::surface_text_width>(c, self.surface(), gaddr<const char>(name)));
		civ3::direct<civ3::engine::surface_fill>(c, ship.hot_spots(), u32(x - again - 0xd),
			u32(y), u32(width), u32(height), k);
	}
	self.window().present(c);
}

void spaceship_screen_mouse_move(rc::Cpu& c, Form self, int32_t x, int32_t y) {
	const Spaceship ship(c, self.addr);
	const int32_t old = ship.hover().get();
	int32_t now = static_cast<int32_t>(civ3::direct<civ3::engine::surface_get_pixel>(c,
		ship.hot_spots(), u32(x), u32(y)));
	if (now == no_spot) now = -1;
	ship.hover() = now;
	if (now == -1) {
		now = civ3::direct<civ3::ui::region_map_at>(c, self.surface().link_spots(),
			x, y, 0, 0);
		ship.hover() = now;
	}
	if (now == info_spot) {
		if (the_game(c).preferences() & hand_preference)
			direct<engine::window_set_cursor_image>(c, self.window(), gaddr<Sprite>(city_cursor_sprite(c).addr), city_cursor_hot_x(c).get(), city_cursor_hot_y(c).get());
		if (now == old) return;
		play_if_sounds(c, ::civ3::source_literals::str_mouseoverleftright.ptr().addr);
	} else if (now != -1 && now < info_spot) {
		if (now != old) play_if_sounds(c, ::civ3::source_literals::str_mouseoverleftright.ptr().addr);
		civ3::direct<civ3::engine::window_set_cursor>(c, self.window(), static_cast<int32_t>(link_cursor));
	} else {
		if (now != -1 && now != old) play_if_sounds(c, ::civ3::source_literals::str_mouseoverleft.ptr().addr);
		civ3::direct<civ3::engine::window_set_cursor>(c, self.window(), static_cast<int32_t>(arrow_cursor));
	}
	if (now == old) return;
	const int32_t tick = ship.tick().get();
	if (old >= 0 && old < 10) {
		civ3::direct<civ3::game::play_sound_effect>(c, 0x22);
		ship.state()[u32(old)] = -1;
		ship.started()[u32(old)] = u32(tick);
	}
	if (now >= 0 && now < 10) {
		civ3::direct<civ3::game::play_sound_effect>(c, 0x21);
		ship.state()[u32(now)] = 1;
		ship.started()[u32(now)] = u32(tick);
	}
	self.window().refresh(c);
}

int32_t spaceship_screen_key(rc::Cpu& c, Form self, uint32_t, int32_t key) {
	const Spaceship ship(c, self.addr);
	if (ship.locked().get()) return 1;
	if (key == 0xd || key == 0x1b) {
		ship.closing() = 1;
		return 1;
	}
	// F1 to F9 and F11.
	if ((key >= 0x70 && key <= 0x78) || key == 0x7a) {
		ship.kept_key() = u32(key);
		ship.closing() = 1;
		return 1;
	}
	return 0;
}

int32_t spaceship_screen_open_page(rc::Cpu& c, Form, uint32_t, uint32_t page) {
	civ3::direct<civ3::ui::civilopedia_open>(c, civ3::the_civilopedia(c), page, 1);
	return 0;
}

int32_t spaceship_screen_show_entry(rc::Cpu& c, Form, uint32_t, uint32_t entry) {
	civ3::direct<civ3::ui::civilopedia_show_entry>(c, civ3::the_civilopedia(c),
		static_cast<int32_t>(entry), 1);
	return 0;
}

void spaceship_screen_click(rc::Cpu& c, Form self, int32_t x, int32_t y) {
	const Spaceship ship(c, self.addr);
	const int32_t spot = static_cast<int32_t>(civ3::direct<civ3::engine::surface_get_pixel>(c,
		ship.hot_spots(), u32(x), u32(y)));
	if (spot == no_spot) return;
	if (spot >= info_spot && spot <= launch_spot) {
		self.window().invoke_button(c, spot);
		return;
	}
	if (spot < 0 || spot >= civ3::the_scenario(c).rules().spaceship_part_count().get()) return;
	if (ship.built().get() >> (spot & 31) & 1) return;
	const uint32_t part = u32(spot);
	const auto building = [&] { return ship.building()[part].get(); };
	const auto held_by = [&] { return ship.city()[part].get(); };
	const uint32_t popup = civ3::direct<civ3::ui::get_popup_form>(c).addr;
	civ3::direct<civ3::ui::popup_clear_choices>(c, civ3::Popup(c, popup), 0x42, 0);
	civ3::direct<civ3::game::play_sound_effect>(c, 0x24);
	// The cities of the player's that can build it, but the one that does.
	int32_t choices = 0;
	const IdList list = the_city_list(c);
	for (int32_t id = 0; id <= list.last(); ++id) {
		const uint32_t at = list.object(id);
		if (!at || City(c, at).owner() != static_cast<uint32_t>(civ3::the_main_screen(c).screen_player().get())) continue;
		if (!civ3::direct<civ3::cities::can_build_improvement>(c, civ3::City(c, at),
			static_cast<int32_t>(building()), 0)) continue;
		if (id == held_by()) continue;
		++choices;
		civ3::temp_str(c).bytes()[0] = 0;
		const uint32_t turns = label(c, 0x370);
		const uint32_t slow = static_cast<uint32_t>(civ3::direct<civ3::cities::turns_to_build>(c, civ3::City(c, at), 1,
			static_cast<int32_t>(building()), false));
		const uint32_t fast = static_cast<uint32_t>(civ3::direct<civ3::cities::turns_to_build>(c, civ3::City(c, at), 1,
			static_cast<int32_t>(building()), true));
		civ3::crt::format(c, civ3::temp_str(c).addr, ::source_literals::str_spaceship_city_turns.ptr().addr,
			civ3::crt::string_arg(c, at + city_name),
			static_cast<int32_t>(fast),
			static_cast<int32_t>(slow),
			civ3::crt::string_arg(c, turns));
		civ3::direct<civ3::ui::popup_add_choice>(c, Popup(c, popup).choices_storage().addr, civ3::temp_str(c).addr, id);
	}
	if (choices == 0) {
		const uint32_t entry = static_cast<uint32_t>(civ3::direct<civ3::ui::civilopedia_link>(c,
			civ3::the_civilopedia(c), static_cast<int32_t>(building()),
			static_cast<int32_t>(part_page)));
		civ3::direct<civ3::ui::popup_add_choice>(c, Popup(c, popup).choices_storage().addr, label(c, 0x6fc), static_cast<int32_t>(entry));
	}
	direct<popup_set_title>(c, Popup(c, popup), gaddr<const char>(label(c, 0x700)));
	const int32_t chosen = civ3::direct<civ3::ui::popup_show>(c, civ3::Popup(c, popup), 0, 0);
	if (chosen == -1) return;
	if (choices == 0) {
		civ3::direct<civ3::ui::civilopedia_show_entry>(c, civ3::the_civilopedia(c), chosen, 1);
		return;
	}
	const uint32_t at = list.object(chosen);
	const City city(c, at);
	civ3::direct<civ3::engine::text_param_string>(c, 0, at + city_name, -1, -1);
	// The parameters of its question: what it builds now, with its link and
	// its name, how many turns' worth its queue holds, and the part's.
	const int32_t order_id = city.order().id();
	const int32_t kind = city.order().type() == 1 ? static_cast<int32_t>(civ3::direct<civ3::biq::building::civilopedia_kind>(c,
		u32(order_id))) : 9;
	const uint32_t entry = static_cast<uint32_t>(civ3::direct<civ3::ui::civilopedia_link>(c, civ3::the_civilopedia(c),
		order_id, kind));
	const auto entry_name = [&] { return the_civilopedia(c).entry(static_cast<int32_t>(entry)).name().addr; };
	append_link(c, entry_name());
	append_link_end(c, static_cast<int32_t>(entry));
	civ3::direct<civ3::engine::text_param_string>(c, 1, civ3::temp_str(c).addr, -1, -1);
	civ3::direct<civ3::engine::text_param_string>(c, 2, entry_name(), -1, -1);
	civ3::direct<civ3::engine::text_param_int>(c, 0, city.queue_count());
	append_link(c, building_of(c, static_cast<int32_t>(building())).name().addr);
	append_link_end(c, civ3::direct<civ3::ui::civilopedia_link>(c,
		civ3::the_civilopedia(c), static_cast<int32_t>(building()),
		static_cast<int32_t>(part_page)));
	civ3::direct<civ3::engine::text_param_string>(c, 5, civ3::temp_str(c).addr, -1, -1);
	civ3::direct<civ3::engine::text_param_string>(c, 4,
		building_of(c, static_cast<int32_t>(building())).name().addr, -1, -1);
	const uint32_t queue_text = label(c, city.queue_count() == 1 ? 0x708 : 0x704);
	civ3::direct<civ3::engine::text_param_string>(c, 3, queue_text, -1, -1);
	civ3::direct<civ3::engine::surface_reset_links>(c, Popup(c, popup).form().surface());
	Popup(c, popup).set_script_text(c, civ3::script_path(c).addr, ::source_literals::str_ssview_switch_prod.ptr().addr, -1, 0, 0x40, 0);
	const int32_t answer = civ3::direct<civ3::ui::popup_show>(c, civ3::Popup(c, popup), 0, 0);
	if (civ3::direct<civ3::net::is_multiplayer>(c)) {
		direct<mp_send_spaceship_choice>(c, civ3::the_mp_object(c), city.id(), held_by(),
		                                 ship.slot()[part].get(), static_cast<int32_t>(building()), answer);
		return;
	}
	switch (answer) {
	case -1:
		return;
	case 0:
		(civ3::direct<civ3::ui::spaceship_screen_close>(c, self), civ3::previous_result(c));
		civ3::direct<civ3::engine::window_show>(c, civ3::Window(c, civ3::the_main_screen(c).addr));
		civ3::direct<civ3::cities::zoom_to>(c, civ3::City(c, at), 0);
		civ3::direct<civ3::ui::spaceship_screen_update>(c, self, false);
		return;
	case 1:
		take_from_city(c, self.addr, spot);
		civ3::direct<civ3::cities::set_production>(c, civ3::City(c, at), 1, static_cast<int32_t>(building()), 1);
		break;
	case 2:
		take_from_city(c, self.addr, spot);
		civ3::direct<civ3::cities::queue_add>(c, civ3::City(c, at), 1, static_cast<int32_t>(building()), 0, true);
		break;
	case 3:
		take_from_city(c, self.addr, spot);
		civ3::direct<civ3::cities::queue_add>(c, civ3::City(c, at), 1, static_cast<int32_t>(building()), -1, true);
		break;
	default:
		break;
	}
	civ3::direct<civ3::ui::spaceship_screen_fill>(c, self);
	self.window().refresh(c);
}

namespace {

// The game's rules allow a space race (Game::flags).
constexpr uint32_t allows_space_race = 0x2;
// The sound of the screen's opening and closing.
constexpr uint32_t door_sound = 0x15;

} // namespace

void spaceship_screen_update(rc::Cpu& c, Form self, bool locked) {
	const Spaceship ship(c, self.addr);
	constexpr uint32_t depth = 0xc;
	if (civ3::direct_at<civ3::net::is_multiplayer>(c, depth) &&
	    civ3::direct_at<civ3::engine::window_shown>(c, depth, civ3::the_right_click_menu(c).form().window()))
		(civ3::direct_at<civ3::ui::window_dismiss>(c, depth, civ3::the_right_click_menu(c).form().window()), civ3::previous_result(c));
	if (!(the_game(c).flags() & allows_space_race)) return;
	ship.kept_key() = 0;
	civ3::direct_at<civ3::ui::spaceship_screen_load>(c, depth, self);
	ship.locked() = locked;
	civ3::direct_at<civ3::game::play_sound_effect>(c, depth, door_sound);
	const auto ticks = [&] { return civ3::platform_at<platform::timer::milliseconds>(c, depth) >> 5; };
	ship.tick() = ticks();
	for (uint32_t k = 0; k < 10; ++k) {
		ship.started()[k] = 0;
		ship.state()[k] = 0;
		ship.alpha()[k] = 0.0f;
	}
	civ3::direct_at<civ3::ui::spaceship_screen_fill>(c, depth, self);
	civ3::direct_at<civ3::ui::spaceship_screen_mark_hot_spots>(c, depth, self);
	// Shown where its art loaded, unless all its parts are built and it was
	// not opened locked.
	if (!ship.loaded().get() || (!locked && (ship.built().get() & all_parts) == all_parts)) {
		civ3::direct_at<civ3::ui::spaceship_screen_close>(c, depth, self);
		return;
	}
	civ3::direct_at<civ3::ui::window_open>(c, depth, self.window(), 0);
	civ3::direct_at<civ3::engine::window_show>(c, depth, self.window());
	// Its own loop until a click or a key closes it, refreshed each 32 ms.
	ship.closing() = 0;
	do {
		if (ticks() > ship.tick().get()) {
			ship.tick() = ticks();
			self.window().refresh_at(c, depth);
		}
		civ3::direct_at<civ3::net::poll>(c, depth);
		civ3::direct_at<civ3::engine::pump_mouse>(c, depth);
		civ3::direct_at<civ3::engine::pump_keyboard>(c, depth);
	} while (!ship.closing().get());
	civ3::direct_at<civ3::engine::window_show>(c, depth, civ3::Window(c, civ3::the_main_screen(c).addr));
	civ3::direct_at<civ3::ui::spaceship_screen_close>(c, depth, self);
	civ3::the_animator(c).map_redraw() = 1;
	// The key that closed it, for the main screen.
	if (const uint32_t key = ship.kept_key().get()) {
		const uint32_t window = civ3::engine::window_graphics(c)->window_handle_at(c, depth);
		civ3::platform_at<platform::timer::post>(c, depth, window, 0x100, key, 0);
		ship.kept_key() = 0;
	}
}

// Its art and hot spots let go, with the door's sound unless all its parts
// are built.
void spaceship_screen_close(rc::Cpu& c, Form self) {
	const Spaceship ship(c, self.addr);
	constexpr uint32_t depth = 0xc;
	if ((ship.built().get() & all_parts) != all_parts) civ3::direct_at<civ3::game::play_sound_effect>(c,
		depth, door_sound);
	civ3::direct_at<civ3::engine::surface_release>(c, depth, ship.hot_spots());
	civ3::direct_at<civ3::engine::sprite_release>(c, depth, ship.background());
	for (uint32_t k = 0; k < 17; ++k) civ3::direct_at<civ3::engine::sprite_release>(c, depth,
		ship.parts()[k]);
	civ3::direct_at<civ3::engine::sprite_release>(c, depth, ship.bar());
	for (uint32_t k = 0; k < 3; ++k) {
		civ3::direct_at<civ3::engine::sprite_release>(c, depth,
			ship.launch_sprites()[k]);
		civ3::direct_at<civ3::engine::sprite_release>(c, depth,
			ship.launched_sprites()[k]);
		civ3::direct_at<civ3::engine::sprite_release>(c, depth,
			ship.info_sprites()[k]);
	}
	civ3::direct<civ3::engine::form_reset>(c, self);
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
	const Spaceship ship(c, self.addr);
	constexpr uint32_t outer = 0x2dc, depth = 0x2e4;
	const Frame frame(c);
	const Surface surface = frame.local<Surface>(0x2c4);
	const UiRect rect = frame.local<UiRect>(0x2d4);
	civ3::direct_at<civ3::engine::surface_construct>(c, outer, surface);
	const uint32_t sw = static_cast<uint32_t>(civ3::the_scenario(c).screen_width().get()), sh = static_cast<uint32_t>(civ3::the_scenario(c).screen_height().get());
	rect.right().set(static_cast<int32_t>(sw));
	rect.bottom().set(static_cast<int32_t>(sh));
	ship.loaded() = 1;
	rect.left().set(0);
	rect.top().set(0);
	const auto race = [&] {
		if (civ3::the_scenario(c).rules().spaceship_part_count() != 10) return false;
		const Ptr<Field<int32_t>> counts = the_scenario(c).rules().spaceship_parts();
		for (uint32_t k = 0; k < 10; ++k)
			if (counts[k] != 1) return false;
		return true;
	};
	if (!race()) {
		ship.loaded() = 0;
		civ3::direct_at<civ3::engine::surface_destruct>(c, outer, surface);
		return;
	}
	if (direct_at<engine::window_set_rect>(c, outer, self, rect, gaddr<const char>(0), 0, Window(c, 0), Window(c, 0),
		engine::WindowFrameMetrics(c, 0))) {
		civ3::direct_at<civ3::engine::surface_destruct>(c, outer, surface);
		return;
	}
	ship.hover() = -1;
	const Surface spots = ship.hot_spots();
	civ3::direct_at<civ3::engine::surface_init>(c, depth, spots, sw, sh, 8, 1, 0, 0);
	civ3::direct_at<civ3::engine::surface_fill>(c, depth, spots, 0, 0, sw, sh, u32(no_spot));
	ship.font() = civ3::ui::font_get_at(c, depth, 0xe, 0, 0);
	ship.underlined_font() = civ3::ui::font_get_at(c, depth + 0xc, 0xe, 4, 0);
	civ3::direct_at<civ3::engine::surface_set_style_brackets>(c, depth, self.surface(),
		0x8000001f, 0xffffffffu, 2, 2);
	ship.built() = 0;
	for (uint32_t k = 0; k < 10; ++k) {
		ship.progress()[k] = 0.0f;
		ship.city()[k] = -1;
		ship.building()[k] = -1;
	}
	for (int32_t b = 0; b < civ3::the_scenario(c).building_count(); ++b) {
		const int32_t part = building_of(c, b).spaceship_part().get();
		if (part != -1) ship.building()[u32(part)] = b;
	}
	civ3::direct_at<civ3::engine::surface_init>(c, depth, surface, sw, sh, 0, 1, 0, 0);
	const auto read = [&](uint32_t path) {
		const uint32_t file = civ3::direct_at<civ3::paths::scenario_resolve>(c, depth,
			the_scenario(c), path, true).addr;
		civ3::direct_at<civ3::engine::pcx_read>(c, depth, surface, file, 0, 0, 0x100, 1);
	};
	// The whole picture into `sprite`, of its jgl surface's size.
	const auto whole = [&](uint32_t sprite) {
		const Surface s = surface;
		uint32_t width = 0, height = 0;
		if (s.jgl_surface()) {
			height = ::civ3::JglSurface(c, s.jgl_surface()).height_at(c, depth);
			if (s.jgl_surface()) width = ::civ3::JglSurface(c, s.jgl_surface()).width_at(c, depth);
		}
		civ3::direct_at<civ3::engine::sprite_copy_surface>(c, depth, civ3::Sprite(c, sprite),
			surface, 0, 0, static_cast<int32_t>(width), static_cast<int32_t>(height), 1, 1);
	};
	const auto cut = [&](uint32_t sprite, uint32_t x, uint32_t y, uint32_t w, uint32_t h) {
		civ3::direct_at<civ3::engine::sprite_copy_surface>(c, depth, civ3::Sprite(c, sprite),
			surface, static_cast<int32_t>(x), static_cast<int32_t>(y), static_cast<int32_t>(w),
			static_cast<int32_t>(h), 1, 1);
	};
	read(::source_literals::str_ship_background.ptr().addr);
	whole(ship.background().addr);
	for (uint32_t k = 0; k < 17; ++k) {
		read(::civ3::image_strings::spaceship_part_files(c)[k].get());
		whole(ship.parts()[k].addr);
	}
	read(::source_literals::str_ship_progress_bar.ptr().addr);
	whole(ship.bar().addr);
	read(::source_literals::str_ship_launch_button.ptr().addr);
	for (uint32_t k = 0; k < 3; ++k) cut(ship.launched_sprites()[k].addr, 1, 1 + 0x44 * k, 0x97, 0x43);
	for (uint32_t k = 0; k < 3; ++k) cut(ship.launch_sprites()[k].addr, 0x99, 1 + 0x44 * k, 0x97, 0x43);
	read(::source_literals::str_ship_big_brother.ptr().addr);
	cut(ship.info_sprites()[0].addr, 1, 1, 0x20, 0x20);
	cut(ship.info_sprites()[1].addr, 0x21, 1, 0x20, 0x20);
	cut(ship.info_sprites()[2].addr, 0x40, 1, 0x20, 0x20);
	civ3::direct_at<civ3::engine::surface_release>(c, depth, surface);
	civ3::direct_at<civ3::engine::surface_destruct>(c, depth, surface);
}

// The hot spots' map marked: the surface cleared to none, then each part's
// pixels (of the art's 17, but the 12th and 13th, whose bits are a part's
// one) keyed with the part's index where it is not built and its building
// needs no tech or one the screen's player has; then the launch button's
// area, the close box (where not all ten parts are built) and the info
// button's, at their places on the art, which is centred on the screen.
void spaceship_screen_mark_hot_spots(rc::Cpu& c, Form self) {
	const Spaceship ship(c, self.addr);
	constexpr uint32_t depth = 0x1c;
	const Surface spots = ship.hot_spots();
	const int32_t sw = civ3::the_scenario(c).screen_width(), sh = civ3::the_scenario(c).screen_height();
	const int32_t x = sw / 2 - ship.background().width() / 2;
	const int32_t y = sh / 2 - ship.background().height() / 2;
	civ3::direct_at<civ3::engine::surface_fill>(c, depth, spots, 0, 0, u32(sw), u32(sh),
		u32(no_spot));
	for (uint32_t k = 0; k < 17; ++k) {
		const uint32_t bit = part_bits[k];
		if (!bit || (bit & (bit - 1)) || !((1u << k) & 0x1cfffu)) continue;
		int32_t index = -1;
		for (int32_t v = static_cast<int32_t>(bit); v; v >>= 1) ++index;
		if (ship.built().get() & bit) continue;
		const uint32_t building = ship.building()[u32(index)].get();
		const int32_t tech = building_of(c, static_cast<int32_t>(building)).required_tech().get();
		if (tech != -1) {
			const uint32_t screen = static_cast<uint32_t>(civ3::the_main_screen(c).screen_player().get());
			if (!civ3::direct_at<civ3::players::has_tech>(c, depth,
				player(c, screen), tech))
				continue;
		}
		civ3::direct_at<civ3::engine::sprite_draw_keyed>(c, depth,
			ship.parts()[k], spots, u32(x), u32(y),
			u32(index), civ3::Palette(c, 0));
	}
	civ3::direct_at<civ3::engine::surface_fill>(c, depth, spots, u32(x + 0x30f), u32(y + 0x1d5),
		0x97, 0x43, u32(launch_spot));
	if ((ship.built().get() & all_parts) != all_parts)
		civ3::direct_at<civ3::engine::sprite_draw_keyed>(c, depth, civ3::Sprite(c, ship_exit_box(c).addr),
			spots, u32(x + 0x3b8), u32(y + 0x2ce), u32(close_spot), civ3::Palette(c, 0));
	civ3::direct_at<civ3::engine::surface_fill>(c, depth, spots, u32(x + 0x319), u32(y + 0x171),
		0x97, 0x34, u32(info_spot));
}

// The parts the screen's player has, and for the others the city of its
// that builds each: the one whose order it is, with its progress, else the
// last whose queue holds it, with its place there.
void spaceship_screen_fill(rc::Cpu& c, Form self) {
	const Spaceship ship(c, self.addr);
	constexpr uint32_t depth = 0x1c;
	const uint32_t me = static_cast<uint32_t>(civ3::the_main_screen(c).screen_player().get());
	const Player p = player(c, me);
	// The scenario may have fewer kinds of part than the screen's ten: the
	// original reads on past the player's array into the heap, where the
	// rewrite takes them as not built (docs/re/departures.md, "The spaceship
	// screen's parts past the scenario's"). With none the array is null, which
	// both fault on.
	const int32_t kinds = civ3::the_scenario(c).rules().spaceship_part_count();
	ship.built() = 0;
	for (uint32_t k = 0; k < 10; ++k) {
		const bool has = (static_cast<int32_t>(k) < kinds || kinds == 0) && p.spaceship_parts()[k] >= 1;
		if (has) ship.built() |= 1u << k;
		ship.progress()[k].set(has ? 1.0f : 0.0f);
		ship.city()[k] = -1;
		ship.slot()[k] = -1;
	}
	const IdList list = the_city_list(c);
	const auto part_of = [&](int32_t building) { return building_of(c, building).spaceship_part().get(); };
	for (int32_t id = 0; id <= list.last(); ++id) {
		const uint32_t at = list.object(id);
		if (!at) continue;
		const City city(c, at);
		if (city.owner() != me) continue;
		if (city.order().type() == City::improvement) {
			if (const int32_t part = part_of(city.order().id()); part != -1) {
				const float shields = static_cast<float>(civ3::direct_at<civ3::cities::shields_toward_order>(c,
					depth, civ3::City(c, at)));
				const int32_t cost = civ3::direct_at<civ3::cities::order_cost>(c, depth,
					civ3::City(c, at));
				ship.city()[u32(part)] = id;
				ship.slot()[u32(part)] = 0;
				ship.progress()[u32(part)]
				    .set(static_cast<float>(static_cast<double>(shields) / static_cast<double>(cost)));
			}
		}
		for (int32_t k = 0; k < city.queue_count(); ++k) {
			const CityOrder queued = city.queue()[u32(k)];
			if (queued.type() != City::improvement) continue;
			if (const int32_t part = part_of(queued.id()); part != -1) {
				ship.city()[u32(part)] = id;
				ship.slot()[u32(part)] = k + 1;
			}
		}
	}
}

void spaceship_screen_right_click(rc::Cpu& c, Form self, int32_t x, int32_t y) {
	const Spaceship ship(c, self.addr);
	const int32_t spot = static_cast<int32_t>(civ3::direct<civ3::engine::surface_get_pixel>(c,
		ship.hot_spots(), u32(x), u32(y)));
	if (spot == info_spot) {
		civ3::direct<civ3::ui::civilopedia_open>(c, civ3::the_civilopedia(c),
			::source_literals::str_gcon_spaceship.ptr().addr, 1);
		return;
	}
	if (spot >= civ3::the_scenario(c).building_count().get()) return;
	const uint32_t entry = static_cast<uint32_t>(civ3::direct<civ3::ui::civilopedia_link>(c, civ3::the_civilopedia(c),
		ship.building()[u32(spot)].get(), static_cast<int32_t>(part_page)));
	civ3::direct<civ3::ui::civilopedia_show_entry>(c, civ3::the_civilopedia(c),
		static_cast<int32_t>(entry), 1);
}

void spaceship_screen_button(rc::Cpu& c, Form self, int32_t id) {
	const Spaceship ship(c, self.addr);
	switch (id) {
	case info_spot:
		direct<spaceship_screen_parts_popup>(c, self);
		return;
	case close_spot:
		ship.closing() = 1;
		return;
	case launch_spot:
		if ((ship.built().get() & all_parts) == all_parts) {
			play_if_sounds(c, ::source_literals::str_spacelaunch.ptr().addr);
			civ3::direct<civ3::game::play_sound_effect>(c, 0x23);
			ship.closing() = 1;
		} else {
			play_if_sounds(c, ::source_literals::str_spacebuzzer.ptr().addr);
			civ3::direct<civ3::game::play_sound_effect>(c, 0x25);
		}
		return;
	default:
		civ3::direct<civ3::game::play_sound_effect>(c, 0x24);
	}
}

void spaceship_screen_parts_popup(rc::Cpu& c, Form) {
	const uint32_t popup = civ3::direct<civ3::ui::get_popup_form>(c).addr;
	civ3::direct<civ3::ui::popup_clear_choices>(c, civ3::Popup(c, popup), 0, 0);
	direct<popup_set_title>(c, Popup(c, popup), gaddr<const char>(label(c, 0x72c)));
	civ3::temp_str(c).bytes()[0] = 0;
	{
		const uint32_t d = label(c, 0x718), e = label(c, 0x728), g = label(c, 0x724), h = label(c, 0x71c);
		civ3::crt::format(c, civ3::temp_str(c).addr, ::source_literals::str_spaceship_parts_head.ptr().addr,
			civ3::crt::string_arg(c, h),
			civ3::crt::string_arg(c, g),
			civ3::crt::string_arg(c, e),
			civ3::crt::string_arg(c, d));
	}
	civ3::direct<civ3::ui::popup_add_text>(c, civ3::Popup(c, popup), civ3::temp_str(c).addr, false);
	const auto part_count = [&] { return civ3::the_scenario(c).rules().spaceship_part_count().get(); };
	int32_t needed = 0;
	const Ptr<Field<int32_t>> needs = the_scenario(c).rules().spaceship_parts();
	for (int32_t k = 0; k < part_count(); ++k) needed = static_cast<int32_t>(u32(needed) + u32(needs[u32(k)]));
	// Every other player in the game but the first, the barbarians: what it has
	// of the parts where the screen's player has a spy with it, else its name.
	for (int32_t p = 1; p < 32; ++p) {
		const Player who = player(c, u32(p));
		const int32_t me = civ3::the_main_screen(c).screen_player().get();
		if (!(the_game(c).player_bits() & (1u << (who.id() & 31))) || me == p) continue;
		if (player(c, u32(me)).spy()[u32(p)]) {
			int32_t has = 0;
			const Ptr<Field<int16_t>> parts = who.spaceship_parts();
			for (int32_t k = 0; k < part_count(); ++k) has += parts[u32(k)].get();
			int32_t building_parts = 0;
			const IdList list = the_city_list(c);
			for (int32_t id = 0; id <= list.last(); ++id) {
				const uint32_t at = list.object(id);
				if (!at) continue;
				const City city(c, at);
				if (city.owner() != u32(p) || city.order().type() != 1) continue;
				if (building_of(c, city.order().id()).spaceship_part().get() != -1) ++building_parts;
			}
			const uint32_t name = civ3::direct<civ3::players::civ_formal_name>(c, civ3::Player(c, who.addr)).addr;
			civ3::crt::format(c, civ3::temp_str(c).addr, ::source_literals::str_spaceship_parts_line.ptr().addr,
				civ3::crt::string_arg(c, name),
				static_cast<int32_t>(u32(has)),
				static_cast<int32_t>(u32(building_parts)),
				static_cast<int32_t>(u32(needed)));
		} else {
			civ3::temp_str(c).bytes()[0] = 0;
			const uint32_t noun = civ3::direct<civ3::players::civ_noun>(c, civ3::Player(c, who.addr)).addr;
			civ3::crt::format(c, civ3::temp_str(c).addr, ::source_literals::str_spaceship_parts_unknown.ptr().addr,
				civ3::crt::string_arg(c, label(c, 0x714)),
				civ3::crt::string_arg(c, noun));
		}
		civ3::direct<civ3::ui::popup_add_text>(c, civ3::Popup(c, popup), civ3::temp_str(c).addr, false);
	}
	civ3::direct<civ3::ui::popup_show>(c, civ3::Popup(c, popup), 0, 0);
}

// Its form, its hot spots' surface, its background's and its progress
// bar's sprites, its 17 parts' pictures, the launch button's six (three
// each of launch and launched, one array) and the info buttons' three, and
// its vtables.
namespace {
constexpr uint32_t part_pictures = 17, launch_pictures = 6, info_pictures = 3;
void construct_sprites(rc::Cpu& c, uint32_t at, uint32_t n) {
	direct<crt::eh_vector_constructor_iterator>(c, gaddr<void>(at), Sprite::size, n, ::civ3::code_of<&civ3::engine::sprite_construct>().addr,
	                                            ::civ3::code_of<&civ3::engine::sprite_destruct>().addr);
}
void destruct_sprites(rc::Cpu& c, uint32_t at, uint32_t n) {
	direct<crt::eh_vector_destructor_iterator>(c, gaddr<void>(at), Sprite::size, n, ::civ3::code_of<&civ3::engine::sprite_destruct>().addr);
}
} // namespace
Form spaceship_screen_construct(rc::Cpu& c, Form self) {
	const Spaceship ship(c, self.addr);
	const uint32_t a = self.addr;
	civ3::direct<civ3::engine::form_construct>(c, civ3::Form(c, a));
	civ3::direct<civ3::engine::surface_construct>(c, ship.hot_spots());
	construct_sprite(c, ship.background().addr);
	construct_sprites(c, ship.parts().addr, part_pictures);
	construct_sprite(c, ship.bar().addr);
	construct_sprites(c, ship.launch_sprites().addr, launch_pictures);
	construct_sprites(c, ship.info_sprites().addr, info_pictures);
	self.window().vfptr() = CIV3_VTABLE(spaceship_screen_vtable);
	self.surface().vfptr() = CIV3_VTABLE(spaceship_screen_part_vtable);
	return self;
}
void spaceship_screen_destruct(rc::Cpu& c, Form self) {
	const Spaceship ship(c, self.addr);
	const uint32_t a = self.addr;
	destruct_sprites(c, ship.info_sprites().addr, info_pictures);
	destruct_sprites(c, ship.launch_sprites().addr, launch_pictures);
	destruct_sprite(c, ship.bar().addr);
	destruct_sprites(c, ship.parts().addr, part_pictures);
	destruct_sprite(c, ship.background().addr);
	civ3::direct<civ3::engine::surface_destruct>(c, ship.hot_spots());
	civ3::direct<civ3::engine::form_destruct>(c, civ3::Form(c, a));
}

uint32_t spaceship_screen_delete(rc::Cpu& c, Form self, uint32_t flags) {
	direct<spaceship_screen_destruct>(c, self);
	if (flags & 1) direct<crt::operator_delete>(c, gaddr<void>(self.addr));
	return self.addr;
}

uint32_t spaceship_screen_part_delete(rc::Cpu& c, uint32_t surface, uint32_t flags) {
	return spaceship_screen_delete(c, Form::from_surface(Surface(c, surface)), flags);
}

void mp_send_spaceship_choice(rc::Cpu& c, MpObject self, int32_t city, int32_t from, int32_t slot, int32_t building, int32_t choice) {
	// The message, in the original's frame: its head, made for its kind and
	// size, and these fields. Its kind is none of the few that go out in any
	// state of the connection.
	constexpr uint32_t depth = 0x48;
	const net::SpaceshipChoiceMessage message = Frame(c).local<net::SpaceshipChoiceMessage>(depth);
	direct_at<net::message_make>(c, depth, message.head(), net::SpaceshipChoiceMessage::kind, depth, 0u, int32_t{net::to_all});
	message.city() = city;
	message.other() = from;
	message.entry() = slot;
	message.part() = building;
	message.choice() = choice;
	message.player() = the_main_screen(c).screen_player().get();
	if (self.started()) direct_at<net::message_send>(c, depth, 0, message.head(), 8u);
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
