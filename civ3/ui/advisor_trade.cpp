// The trade advisor (civ3/include/civ3/ui/advisor_trade.h).

#include "civ3/engine/native/feedback.h"
#include "civ3/net/layer_globals.h"
#include "civ3/ui/front_end.h"
#include "civ3/ui/art_assets.h"
#include "civ3/engine/native/form_fill.h"
#include "civ3/guest/frame.h"
#include "civ3/engine/window_graphics.h"
#include "civ3/ui/native/ui_styles.h"
#include "civ3/engine/native/text_alignment.h"
#include "civ3/engine/native/text_flow.h"
#include "civ3/engine/native/text_markup.h"
#include "civ3/engine/files.h"
#include "civ3/engine/native/drawing.h"
#include "civ3/engine/native/snippets.h"
#include "civ3/engine/native/sprites.h"
#include "civ3/engine/native/surface_drawing.h"
#include "civ3/engine/native/text_helpers.h"
#include "civ3/ui/native/scroll_bar_input.h"
#include "civ3/engine/native/window_helpers.h"
#include "civ3/engine/native/window_tooltip.h"
#include "civ3/net/multiplayer.h"
#include "civ3/ui/main_screen.h"
#include "civ3/game/scenario.h"
#include "civ3/game/city.h"
#include "civ3/game/trade_net.h"
#include "civ3/ui/advisor_base.h"
#include "civ3/ui/advisors_form.h"
#include "civ3/ui/civilopedia.h"
#include "civ3/ui/diplomacy_form.h"
#include "civ3/ui/regions.h"
#include "civ3/ui/scroll_bar.h"
#include "civ3/source_literals.h"
#include "civ3/ui/source_literals.h"
#include "civ3/guest/override.h"
#include "civ3/guest/bytes.h"

namespace {
namespace source_literals {

CIV3_STRING(str_good_and_civ, "%s %s (%s)");
CIV3_STRING(str_three_texts, "%s %s %s");
CIV3_STRING(str_two_texts_exclaimed, "%s %s!");

} // namespace source_literals
} // namespace

#include "civ3/crt/format.h"
#include "civ3/ui/advisor_trade.h"

#include "civ3/game/biq/resource.h"
#include "civ3/game/game.h"
#include "civ3/game/player.h"
#include "civ3/ui/screen_lifetimes.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/map_renderer.h"
#include "civ3/ui/civilopedia_records.h"
#include "civ3/crt/runtime.h"
#include "civ3/game/map.h"
#include "civ3/game/tile.h"
#include "civ3/game/biq/resource.h"
#include <string>

#include <cstring>

CIV3_HAND_WRITTEN(button_create);
CIV3_HAND_WRITTEN(player_civ_noun);
CIV3_HAND_WRITTEN(civilopedia_open);
CIV3_HAND_WRITTEN(operator_new);
CIV3_HAND_WRITTEN(tile_resource_visible_to);
CIV3_HAND_WRITTEN(trade_net_tile_connected);
CIV3_HAND_WRITTEN(feedback_play);
CIV3_HAND_WRITTEN(feedback_on);
CIV3_HAND_WRITTEN(window_set_cursor_image);
CIV3_HAND_WRITTEN(window_show_tip);
CIV3_HAND_WRITTEN(window_invalidate);
CIV3_HAND_WRITTEN(civilopedia_show_entry);
CIV3_HAND_WRITTEN(civilopedia_link);
CIV3_HAND_WRITTEN(city_has_resource);
CIV3_HAND_WRITTEN(diplomacy_form_do_diplomacy);
CIV3_HAND_WRITTEN(form_clear);
CIV3_HAND_WRITTEN(is_multiplayer);
CIV3_HAND_WRITTEN(operator_delete);
CIV3_HAND_WRITTEN(player_can_export);
CIV3_HAND_WRITTEN(player_trades_resource_with);
CIV3_HAND_WRITTEN(region_map_add);
CIV3_HAND_WRITTEN(scroll_bar_create);
CIV3_HAND_WRITTEN(scroll_bar_set_position);
CIV3_HAND_WRITTEN(scroll_bar_set_range);
CIV3_HAND_WRITTEN(sprite_draw);
CIV3_HAND_WRITTEN(sprite_draw_shaded);
CIV3_HAND_WRITTEN(surface_copy_same_area);
CIV3_HAND_WRITTEN(surface_draw_text);
CIV3_HAND_WRITTEN(surface_draw_text_at);
CIV3_HAND_WRITTEN(surface_draw_text_in_rect);
CIV3_HAND_WRITTEN(surface_set_font);
CIV3_HAND_WRITTEN(surface_set_style0);
CIV3_HAND_WRITTEN(surface_text_width);
CIV3_HAND_WRITTEN(tooltip_hide);
CIV3_HAND_WRITTEN(window_set_cursor);
CIV3_HAND_WRITTEN(advisor_click);
CIV3_HAND_WRITTEN(advisor_draw);
CIV3_HAND_WRITTEN(advisor_mouse_move);
CIV3_HAND_WRITTEN(advisors_hover_tabs);
CIV3_HAND_WRITTEN(city_reaches_capital);
CIV3_HAND_WRITTEN(rand);
CIV3_HAND_WRITTEN(text_param_string);
CIV3_HAND_WRITTEN(player_civ_formal_name);
CIV3_HAND_WRITTEN(player_count_resource_offers);
CIV3_HAND_WRITTEN(player_count_resource_spare);
CIV3_HAND_WRITTEN(player_trade_route_to);
CIV3_HAND_WRITTEN(player_uses_received_resource);
CIV3_HAND_WRITTEN(scroll_bar_defaults_small);
CIV3_HAND_WRITTEN(text_spread);

namespace civ3::ui {

namespace {

enum class TradeLabel : uint32_t {
	heading = 0,
	line_list = 1,
	received = 2,
	spare = 3,
	unused = 4,
	connected = 5,
	unconnected = 8,
	trading = 11,
	no_route_heading = 12,
	no_partners = 13,
	same_landmass = 14,
	different_landmass = 15,
	no_route_tip = 16,
	location_separator = 17,
	received_city_tip = 18,
	resource_and_civ_tip = 19,
	war_tip = 20,
	our_embargo_tip = 21,
	their_embargo_tip = 22,
};

Text<0x104> trade_label(TradeAdvisor trade, TradeLabel label) {
	return trade.labels()[static_cast<uint32_t>(label)];
}

bool inside(UiRect box, int32_t x, int32_t y) {
	return x >= box.left() && x <= box.right() && y <= box.bottom() && y >= box.top();
}

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

Player me(rc::Cpu& c) { return player(c, static_cast<uint32_t>(civ3::the_main_screen(c).screen_player().get())); }

void clear_temp(rc::Cpu& c) { civ3::temp_str(c).bytes()[0] = 0; }

void append(rc::Cpu& c, uint32_t to, const char* text) { Bytes(c, to).strcat(text); }
void append_guest(rc::Cpu& c, uint32_t to, uint32_t from) { Bytes(c, to).strcat(Bytes(c, from)); }
uint32_t temp_length(rc::Cpu& c) { return static_cast<uint32_t>(Bytes(c, civ3::temp_str(c).addr).str().size()); }

// The advisor's colours are RGB555's: the originals ask jgl's IsRGB565 (slot
// 0xb4) for each, even for black, which answers 0 (jgl/include/jgl/surface.h,
// SurfaceFormat).

// A font of the size, on the surface, its text black.
void small_font(rc::Cpu& c, uint32_t self, uint32_t size) {
	const uint32_t font = civ3::ui::font_get_at(c, 0, size, 0, 0).addr;
	civ3::direct<civ3::engine::surface_set_font>(c, TradeAdvisor(c, self).advisor().form().surface(), civ3::DrawingFont(c, font),
		civ3::DrawingFont(c, 0), civ3::DrawingFont(c, 0), civ3::DrawingFont(c, 0));
	civ3::direct<civ3::engine::surface_set_style0>(c, TradeAdvisor(c, self).advisor().form().surface(), 0x80000000, ~0u, 2, 2);
}

// The lists' headings' colour.
void red_text(rc::Cpu& c, uint32_t self) {
	const uint32_t colour = 0x80007464;
	civ3::direct<civ3::engine::surface_set_style0>(c, TradeAdvisor(c, self).advisor().form().surface(), colour, ~0u, 2, 2);
}

void draw_temp(rc::Cpu& c, uint32_t self, int32_t x, int32_t y) {
	civ3::direct<civ3::engine::surface_draw_text>(c, TradeAdvisor(c, self).advisor().form().surface(), civ3::temp_str(c).addr,
		u32(x), u32(y), static_cast<int32_t>(temp_length(c)));
}

// The temporary text cut until it is no wider than `room`, four characters
// at a time for "...".
void fit(rc::Cpu& c, uint32_t self, int32_t room) {
	auto wide = static_cast<int32_t>(civ3::direct<civ3::engine::surface_text_width>(c,
		TradeAdvisor(c, self).advisor().form().surface(), civ3::temp_str(c).addr));
	while (wide > room) {
		civ3::temp_str(c).bytes()[temp_length(c) - 4] = 0;
		append(c, civ3::temp_str(c).addr, "...");
		wide = static_cast<int32_t>(civ3::direct<civ3::engine::surface_text_width>(c,
			TradeAdvisor(c, self).advisor().form().surface(), civ3::temp_str(c).addr));
	}
}

// How far apart `count` icons go in `room`: a 36 pixels' icon, squeezed.
int32_t icon_step(int32_t count, int32_t width, int32_t inset) {
	if (count < 2 || count * 0x24 <= width - inset) return 0x24;
	const int32_t step = (width - inset - 0x24) / (count - 1);
	return step < 1 ? 1 : step > 0x24 ? 0x24 : step;
}

uint32_t good_icon(rc::Cpu& c, uint32_t good, uint32_t style) {
	const biq::Resource resource = the_scenario(c).resources()[good];
	return direct<map_renderer_resource_sprite>(c, the_map_renderer(c), resource.icon().get(),
	                                            static_cast<uint8_t>(style) != 0);
}

void draw_shadow(rc::Cpu& c, uint32_t self, uint32_t good, int32_t x, int32_t y) {
	const uint32_t shade = resource_shade(c).get();
	civ3::direct<civ3::engine::sprite_draw_shaded>(c, civ3::Sprite(c, good_icon(c, good, 1)),
		TradeAdvisor(c, self).advisor().form().surface(), u32(x), u32(y), shade, civ3::Palette(c, 0));
}

void draw_icon(rc::Cpu& c, uint32_t self, uint32_t good, int32_t x, int32_t y) {
	civ3::direct<civ3::engine::sprite_draw>(c, civ3::Sprite(c, good_icon(c, good, 0)),
		TradeAdvisor(c, self).advisor().form().surface(), u32(x), u32(y), civ3::Palette(c, 0));
}

// A city of the list at `k`, or 0.
uint32_t city_at(rc::Cpu& c, int32_t id) { return the_city_list(c).object(id); }

bool reaches(rc::Cpu& c, uint32_t city) { return static_cast<uint8_t>(civ3::direct<civ3::cities::reaches_capital>(c,
	civ3::City(c, city))) != 0; }
bool mine(rc::Cpu& c, uint32_t city) { return City(c, city).owner() == static_cast<uint32_t>(civ3::the_main_screen(c).screen_player().get()); }

// The screen's player's cities that do or don't reach its capital.
int32_t count_cities(rc::Cpu& c, bool connected) {
	int32_t count = 0;
	for (int32_t k = 0; k <= the_city_list(c).last().get(); ++k) {
		const uint32_t city = city_at(c, k);
		if (city && mine(c, city) && reaches(c, city) == connected) ++count;
	}
	return count;
}

// The players, from 1, in the game and not the screen's.
template <class Fn> void each_other(rc::Cpu& c, Fn&& fn) {
	for (int32_t p = 1; p < 32; ++p) {
		if (p == civ3::the_main_screen(c).screen_player().get()) continue;
		if (!(the_game(c).player_bits() & (1u << (player(c, u32(p)).id() & 31)))) continue;
		fn(p);
	}
}

bool trades(rc::Cpu& c, int32_t p) {
	return static_cast<uint8_t>(civ3::direct<civ3::players::trades_resource_with>(c, civ3::Player(c, me(c).addr), p)) != 0;
}

bool routed(rc::Cpu& c, int32_t p) {
	return static_cast<uint8_t>(civ3::direct<civ3::players::trade_route_to>(c, civ3::Player(c, me(c).addr), p, true)) != 0;
}

// A civilization the screen may list: one the player has met, or any
// where the debug bits' 4 is set outside a network game.
bool listed(rc::Cpu& c, int32_t p) {
	if (me(c).contact()[u32(p)] & 1) return true;
	return !static_cast<uint8_t>(civ3::direct<civ3::net::is_multiplayer>(c)) && (the_game(c).debug_bits() & 4) == 4;
}

// The civilizations listed that trade no resource with the player, with a
// route to them (or without).
int32_t count_untraded(rc::Cpu& c, bool with_route) {
	int32_t n = 0;
	each_other(c, [&](int32_t p) {
		if (listed(c, p) && !trades(c, p) && routed(c, p) == with_route) ++n;
	});
	return n;
}

int32_t count_trades(rc::Cpu& c) {
	int32_t count = 0;
	each_other(c, [&](int32_t p) { count += trades(c, p); });
	return count;
}

void show_scroll(rc::Cpu& c, ScrollBar bar, int32_t over, Field<int32_t> position) {
	direct<scroll_bar_set_range>(c, bar, 0, over);
	direct<scroll_bar_set_position>(c, bar, position.get());
	bar.form().window().open(c, 0);
}

} // namespace

void trade_reset(rc::Cpu& c, uint32_t self) {
	const TradeAdvisor trade(c, self);
	trade.tip_text().bytes()[0] = 0;
	TradeAdvisor(c, self).cursor_set() = 0;
	TradeAdvisor(c, self).busy() = 0;
	trade.advisor().said_at() = 0;
	trade.advisor().faded_at() = 0;
	trade.advisor().fade() = 0;
	trade.advisor().fading() = 0;
	for (uint32_t k = 0; k < trade.labels().count; ++k) trade.labels()[k].bytes()[0] = 0;
	TradeAdvisor(c, self).hover()[0] = -1;
	const auto box = [](UiRect rect, int32_t l, int32_t t, int32_t r, int32_t b) {
		rect.left() = l;
		rect.top() = t;
		rect.right() = r;
		rect.bottom() = b;
	};
	box(trade.received_box(), 0x54, 0x6c, 0x315, 0xac);
	box(trade.spare_box(), 0x54, 0xac, 0x315, 0xec);
	box(trade.unused_box(), 0x54, 0xec, 0x315, 300);
	const RegionMap regions = trade.regions();
	for (int32_t k = 0, y = 0x16b; k < 7; ++k, y += 0x2c) {
		box(trade.city_boxes()[u32(k)], 0x10e, y, 0x214, y + 0x2c);
		civ3::direct<civ3::ui::region_map_add>(c, regions, k, 0, 0x10e, y, 0x106, 0x2c, 0);
	}
	for (int32_t k = 0, y = 0x13f; k < 8; ++k, y += 0x2c) {
		box(trade.civ_boxes()[u32(k)], 0x243, y, 0x3b7, y + 0x2c);
		civ3::direct<civ3::ui::region_map_add>(c, regions, k + 7, 0, 0x243, y, 0x174, 0x2c, 0);
	}
	trade.label_font() = civ3::ui::font_get_at(c, 0, 0xc, 0, 0).addr;
	TradeAdvisor(c, self).offset_unconnected() = 0;
	TradeAdvisor(c, self).offset_connected() = 0;
	trade.unknown_22e0() = 0;
	for (uint32_t k = 0; k < 0x23; ++k) TradeAdvisor(c, self).civ_ids()[k] = -1;
	civ3::direct<civ3::ui::scroll_bar_defaults_small>(c);
	const auto create_bar = [&](ScrollBar bar, int32_t x, int32_t id) {
		civ3::direct<civ3::ui::scroll_bar_create>(c, bar, x, 0x157, 10, 0x142, self, id, 0);
		bar.form().window().close(c);
	};
	create_bar(trade.scroll_civs(), 0x3c0, 0);
	create_bar(trade.scroll_cities(), 0x216, 1);
	create_bar(trade.scroll_connected(), 0xf4, 2);
	const Button close = trade.close();
	civ3::direct<civ3::ui::button_create>(c, close, 0, 10, 0x3b8, 0x2ce, 0x48, 0x30, self, 0);
	for (uint32_t k = 0; k < close.images().count; ++k) close.images()[k] = civ3::advisor_close_sprites(c)[k].addr;
	close.control().form().window().close(c);
}

void trade_button(rc::Cpu& c, uint32_t self, int32_t id) {
	if (id == 10) Window(c, Window(c, self).parent()).invoke_button(c, 0);
}

int32_t trade_count_routed(rc::Cpu& c, uint32_t) { return count_untraded(c, true); }
int32_t trade_count_no_route(rc::Cpu& c, uint32_t) { return count_untraded(c, false); }

void trade_arrange(rc::Cpu& c, uint32_t self) {
	const TradeAdvisor trade(c, self);
	const int32_t partners = count_trades(c);
	const auto routes = static_cast<int32_t>(direct<trade_count_routed>(c, self));
	const auto none = static_cast<int32_t>(direct<trade_count_no_route>(c, self));
	const int32_t lines = (routes > 0 ? 1 : routes) + partners + none + routes;
	if (lines < 8)
		trade.scroll_civs().form().window().close(c);
	else
		show_scroll(c, trade.scroll_civs(), lines - 7, trade.offset_civs());
	if (const int32_t n = count_cities(c, false); n > 7)
		show_scroll(c, trade.scroll_cities(), n - 7, trade.offset_unconnected());
	else
		trade.scroll_cities().form().window().close(c);
	if (const int32_t n = count_cities(c, true); n > 0x13)
		show_scroll(c, trade.scroll_connected(), n - 0x13, trade.offset_connected());
	else
		trade.scroll_connected().form().window().close(c);
}

void trade_paint(rc::Cpu& c, uint32_t self) {
	const Form form = TradeAdvisor(c, self).advisor().form();
	const uint32_t own = form.surface().jgl_surface();
	direct<engine::form_clear>(c, form, own ? engine::WindowSurface(c, own).clear_colour(c) : 0xff);
	const Surface back = civ3::the_advisors(c).form().surface();
	const uint32_t picture = back.jgl_surface();
	const uint32_t h = picture ? civ3::engine::WindowSurface(c, picture).height(c) : 0;
	const uint32_t w = picture ? civ3::engine::WindowSurface(c, picture).width(c) : 0;
	civ3::direct<civ3::engine::surface_copy_same_area>(c, back,
		TradeAdvisor(c, self).advisor().form().surface(), 0x42, 0, w - 0x42, h);
	trade_draw_heading(c, self);
	trade_draw_resources(c, self);
	trade_draw_connected(c, self);
	trade_draw_unconnected(c, self);
	trade_draw_civs(c, self);
	trade_arrange(c, self);
	civ3::direct<civ3::ui::advisor_draw>(c, civ3::Advisor(c, self));
}

void trade_draw_heading(rc::Cpu& c, uint32_t self) {
	// The heading's rectangle, where the original's frame has it.
	constexpr uint32_t depth = 0x20;
	const Clip rect = Frame(c).local<Clip>(0x10);
	const uint32_t font = civ3::ui::font_get_at(c, depth, 0x18, 0, 0).addr;
	civ3::direct_at<civ3::engine::surface_set_font>(c, depth, TradeAdvisor(c, self).advisor().form().surface(),
		civ3::DrawingFont(c, font), civ3::DrawingFont(c, 0), civ3::DrawingFont(c, 0), civ3::DrawingFont(c, 0));
	civ3::direct_at<civ3::engine::surface_set_style0>(c, depth, TradeAdvisor(c, self).advisor().form().surface(), 0x80000000, ~0u,
		2, 2);
	clear_temp(c);
	append_guest(c, civ3::temp_str(c).addr, trade_label(TradeAdvisor(c, self), TradeLabel::heading).addr);
	rect.left() = 0xf7;
	rect.top() = 0x15;
	rect.right() = 0x309;
	rect.bottom() = 0x2f;
	civ3::direct_at<civ3::engine::text_spread>(c, depth, civ3::temp_str(c).addr, 0x104, 0x20, 2);
	const Surface back = civ3::the_advisors(c).form().surface();
	const uint32_t picture = back.jgl_surface();
	const uint32_t w = picture ? civ3::engine::WindowSurface(c, picture).width_at(c, depth) : 0;
	civ3::direct_at<civ3::engine::surface_copy_same_area>(c, depth, back,
		TradeAdvisor(c, self).advisor().form().surface(), 0, 0x15, w, 0x1a);
	civ3::direct_at<civ3::engine::surface_draw_text_in_rect>(c, depth, TradeAdvisor(c, self).advisor().form().surface(),
		civ3::temp_str(c).addr, rect, static_cast<int32_t>(temp_length(c)));
}

void trade_draw_resources(rc::Cpu& c, uint32_t self) {
	small_font(c, self, 0xc);
	clear_temp(c);
	append_guest(c, civ3::temp_str(c).addr, civ3::direct<civ3::players::civ_formal_name>(c, civ3::Player(c, me(c).addr)).addr);
	append(c, civ3::temp_str(c).addr, " - ");
	append_guest(c, civ3::temp_str(c).addr, trade_label(TradeAdvisor(c, self), TradeLabel::line_list).addr);
	draw_temp(c, self, TradeAdvisor(c, self).received_box().left().get() + 0xf, TradeAdvisor(c, self).received_box().top().get() - 0xf);
	clear_temp(c);
	trade_draw_received(c, self);
	trade_draw_spare(c, self);
	trade_draw_unused(c, self);
}

void trade_draw_connected(rc::Cpu& c, uint32_t self) {
	const uint32_t font = civ3::ui::font_get_at(c, 0, 0xc, 0, 0).addr;
	civ3::direct<civ3::engine::surface_set_font>(c, TradeAdvisor(c, self).advisor().form().surface(), civ3::DrawingFont(c, font),
		civ3::DrawingFont(c, 0), civ3::DrawingFont(c, 0), civ3::DrawingFont(c, 0));
	const uint32_t colour = 0x80000de5;
	civ3::direct<civ3::engine::surface_set_style0>(c, TradeAdvisor(c, self).advisor().form().surface(), colour, ~0u, 2, 2);
	clear_temp(c);
	append_guest(c, civ3::temp_str(c).addr, trade_label(TradeAdvisor(c, self), TradeLabel::connected).addr);
	draw_temp(c, self, 0x60, 0x151);
	clear_temp(c);
	auto skip = TradeAdvisor(c, self).offset_connected().get();
	int32_t y = 0x16f, shown = 0;
	for (int32_t k = 0; k <= the_city_list(c).last().get(); ++k) {
		const uint32_t city = city_at(c, k);
		if (!city || !mine(c, city) || !reaches(c, city)) continue;
		if (skip) {
			--skip;
			continue;
		}
		if (shown > 0x12) return;
		append_guest(c, civ3::temp_str(c).addr, City(c, city).name().addr);
		fit(c, self, 0xa0);
		draw_temp(c, self, 0x60, y);
		y += 0x10;
		++shown;
		clear_temp(c);
	}
}

void trade_draw_unconnected(rc::Cpu& c, uint32_t self) {
	auto skip = TradeAdvisor(c, self).offset_unconnected().get();
	small_font(c, self, 0xc);
	clear_temp(c);
	red_text(c, self);
	append(c, civ3::temp_str(c).addr, " ");
	append_guest(c, civ3::temp_str(c).addr, trade_label(TradeAdvisor(c, self), TradeLabel::unconnected).addr);
	draw_temp(c, self, 0x123, 0x151);
	civ3::direct<civ3::engine::surface_text_width>(c, TradeAdvisor(c, self).advisor().form().surface(), civ3::temp_str(c).addr);
	clear_temp(c);
	int32_t shown = 0;
	for (int32_t k = 0; k <= the_city_list(c).last().get(); ++k) {
		const uint32_t city = city_at(c, k);
		if (!city || !mine(c, city) || reaches(c, city)) continue;
		if (skip) {
			--skip;
			continue;
		}
		if (shown < 7) {
			const UiRect box = TradeAdvisor(c, self).city_boxes()[u32(shown)];
			append_guest(c, civ3::temp_str(c).addr, City(c, city).name().addr);
			fit(c, self, 0x50);
			draw_temp(c, self, box.left().get() + 0xf, box.top().get() + 0x11);
			clear_temp(c);
			trade_draw_city_goods(c, self, box.addr, city);
		}
		++shown;
	}
}

void trade_draw_civs(rc::Cpu& c, uint32_t self) {
	auto skip = TradeAdvisor(c, self).offset_civs().get();
	for (uint32_t k = 0; k < 0x23; ++k) TradeAdvisor(c, self).civ_ids()[k] = -1;
	small_font(c, self, 0xc);
	clear_temp(c);
	const int32_t partners = count_trades(c);
	const auto routes = static_cast<int32_t>(direct<trade_count_routed>(c, self));
	const auto none = static_cast<int32_t>(direct<trade_count_no_route>(c, self));
	const TradeAdvisor trade(c, self);
	const auto label = [&](TradeLabel text, int32_t n) {
		const UiRect box = trade.civ_boxes()[u32(n)];
		append_guest(c, civ3::temp_str(c).addr, trade_label(trade, text).addr);
		draw_temp(c, self, box.left().get() + 10, box.top().get() + 0x11);
	};
	const auto black = [&] {
		civ3::direct<civ3::engine::surface_set_style0>(c, TradeAdvisor(c, self).advisor().form().surface(), 0x80000000, ~0u, 2, 2);
	};
	if (partners == 0 && routes == 0 && none == 0) {
		label(TradeLabel::no_partners, 0);
		clear_temp(c);
	}
	int32_t n = 0;
	if (partners > 0 || routes > 0) {
		if (skip == 0) {
			red_text(c, self);
			label(TradeLabel::trading, 0);
			n = 1;
			black();
		} else {
			--skip;
		}
	}
	// A civilization listed: one the player has met, or any in debug mode.
	const auto pass = [&](auto&& wanted) {
		each_other(c, [&](int32_t p) {
			if (!listed(c, p)) return;
			if (n >= 8 || !wanted(p)) return;
			if (skip) {
				--skip;
				return;
			}
			trade_draw_civ(c, self, trade.civ_boxes()[u32(n)].addr, p);
			TradeAdvisor(c, self).civ_ids()[u32(n)] = p;
			++n;
		});
	};
	pass([&](int32_t p) { return trades(c, p); });
	pass([&](int32_t p) { return routed(c, p) && !trades(c, p); });
	if (n < 8 && none > 0) {
		red_text(c, self);
		label(TradeLabel::no_route_heading, n);
		++n;
		black();
	}
	pass([&](int32_t p) { return !routed(c, p); });
}

namespace {

// Each area under the point told of it, with `pressed`; what the last says.
bool explain(rc::Cpu& c, uint32_t self, int32_t x, int32_t y, uint32_t pressed) {
	const TradeAdvisor screen(c, self);
	bool said = false;
	if (inside(screen.received_box(), x, y)) said = direct<trade_explain_received>(c, self, x, y, pressed != 0);
	if (inside(screen.spare_box(), x, y)) said = direct<trade_explain_spare>(c, self, x, y, pressed != 0);
	if (inside(screen.unused_box(), x, y)) said = direct<trade_explain_unused>(c, self, x, y, pressed != 0);
	for (uint32_t k = 0; k < 8; ++k)
		if (inside(screen.city_boxes()[k], x, y)) said = direct<trade_explain_city>(c, self, x, y, pressed != 0);
	for (uint32_t k = 0; k < 8; ++k)
		if (inside(screen.civ_boxes()[k], x, y)) said = direct<trade_explain_civ>(c, self, x, y, pressed != 0);
	return said;
}

} // namespace

namespace {

// What an explanation shows: its tip's rectangle and text, and the label it
// starts with.

// The Civilopedia opened at a resource's entry, the tip hidden first.
void open_resource(rc::Cpu& c, int32_t good) {
	civ3::direct<civ3::engine::tooltip_hide>(c);
	const int32_t section = direct<resource_pedia_section>(c, good);
	const uint32_t link = static_cast<uint32_t>(civ3::direct<civ3::ui::civilopedia_link>(c, civ3::the_civilopedia(c),
		good, section));
	civ3::direct<civ3::ui::civilopedia_show_entry>(c, civ3::the_civilopedia(c),
		static_cast<int32_t>(link), 1);
}

// The tip of the item under the pointer at (x, y), its rectangle
// invalidated, then the text `text` makes (sprintf's, in the caller's
// frame, whose address it gives), its row kept at `kept`; the calls go
// below the caller's frame, `depth`, which may hold the text.
template <class Text>
void show_tip(rc::Cpu& c, uint32_t depth, uint32_t self, Field<int32_t> kept, int32_t row, int32_t x, int32_t y, Text&& text) {
	const TradeAdvisor trade(c, self);
	const UiRect rect = trade.tip_rect();
	rect.left() = x - 0x14;
	rect.top() = y;
	rect.right() = x;
	rect.bottom() = y + 10;
	civ3::direct_at<civ3::engine::window_invalidate>(c, depth, trade.advisor().form().window(), rect);
	const uint32_t made = text();
	const civ3::Text<0x104> tip = trade.tip_text();
	tip.bytes()[0] = 0;
	Bytes(c, tip.addr).strcpy(Bytes(c, made));
	civ3::direct_at<civ3::engine::window_show_tip>(c, depth, civ3::Window(c, self), tip.addr,
		civ3::UiRect(c, rect.addr));
	kept = row;
}

// The city cursor, where the preferences' 0x80000 has it, once; the call
// goes below the caller's frame.
void city_cursor(rc::Cpu& c, uint32_t depth, uint32_t self) {
	if (!(the_game(c).preferences() & 0x80000) || TradeAdvisor(c, self).cursor_set().get()) return;
	civ3::direct_at<civ3::engine::window_set_cursor_image>(c, depth, civ3::Window(c, self),
		gaddr<Sprite>(art_assets::the_city_cursor(c).addr), art_assets::city_cursor_x(c).get(), art_assets::city_cursor_y(c).get());
	TradeAdvisor(c, self).cursor_set() = 1;
}

// The pointer's sound over an item.
void pointer_sound(rc::Cpu& c) {
	if (direct<engine::feedback_on>(c)) direct<engine::feedback_play>(c, ::civ3::source_literals::str_mouseoverright.ptr());
}

// A block of the heap of a flag per good, cleared.
uint32_t good_flags(rc::Cpu& c) {
	const uint32_t goods = u32(the_scenario(c).resource_count());
	if (!goods) return 0;
	const uint32_t block = civ3::direct<civ3::crt::operator_new>(c, goods).addr;
	Bytes(c, block).fill(0, goods);
	return block;
}

} // namespace

bool trade_explain_received(rc::Cpu& c, uint32_t self, int32_t x, int32_t y, bool pressed) {
	const uint32_t used = good_flags(c);
	const auto done = [&](bool said) {
		civ3::direct<civ3::crt::operator_delete>(c, used);
		return said;
	};
	const Player p = me(c);
	const uint32_t capital = city_at(c, p.capital());
	const int32_t left = TradeAdvisor(c, self).received_box().left().get();
	int32_t row = left + 0x46, total = 0;
	for (int32_t g = 0; g < the_scenario(c).resource_count().get(); ++g) {
		if (!civ3::direct<civ3::players::uses_received_resource>(c,
			civ3::Player(c, me(c).addr), g)) continue;
		Bytes(c, used).at<uint8_t>(u32(g)) = 1;
		total += 1 + me(c).spare_resources()[u32(g)].get();
	}
	const int32_t step = icon_step(total, TradeAdvisor(c, self).received_box().right().get() - left, 0x46);
	const Map map = the_map(c);
	// The distance of the city nearest the tile, kept from one tile to
	// the next until a row passes.
	int32_t nearest = 0x5f5e0ff;
	for (int32_t g = 0; g < the_scenario(c).resource_count().get(); ++g) {
		if (!Bytes(c, used).at<uint8_t>(u32(g)).get()) continue;
		int32_t offers = civ3::direct<civ3::players::count_resource_offers>(c,
			civ3::Player(c, me(c).addr), g);
		// The player's tiles of the good on the trade network: each past
		// those it offers away is a row of the city nearest it.
		for (uint32_t i = 0; i < map.tile_count(); ++i) {
			const Tile t = map::tile(c, map, static_cast<int32_t>(i));
			const uint32_t owner = tile::has_colony(c, t) ? static_cast<uint32_t>(::civ3::Tile(c, t.addr).building_owner(c))
			                                              : static_cast<uint32_t>(::civ3::Tile(c, t.addr).get_territory(c)) & 0xff;
			if (!owner || owner != static_cast<uint32_t>(civ3::the_main_screen(c).screen_player().get()) || t.connected_city()[owner] == -1) continue;
			const auto good = civ3::direct<civ3::tile::resource_visible_to>(c,
				civ3::Tile(c, t.addr), static_cast<int32_t>(owner));
			if (good == -1 || good >= the_scenario(c).resource_count().get() ||
			    !biq::resource::is_tradable(c, civ3::the_scenario(c).resources()[u32(good)]) || good != g)
				continue;
			const auto half = static_cast<int32_t>(map.width() >> 1);
			const auto index = static_cast<int32_t>(i & 0xffff);
			const uint32_t ty = u32(index / half) & 0xffff, tx = (u32(index / half & 1) + u32(index % half) * 2) & 0xffff;
			if (!civ3::direct<civ3::trade_net::tile_connected>(c,
				the_trade_net(c), civ3::City(c, capital), static_cast<int32_t>(tx),
				static_cast<int32_t>(ty)))
				continue;
			if (offers) {
				--offers;
				continue;
			}
			uint32_t city = 0;
			for (int32_t k = 0; k <= the_city_list(c).last().get(); ++k) {
				const uint32_t at = city_at(c, k);
				if (!at || !mine(c, at)) continue;
				const int32_t dx = static_cast<int32_t>(tx) - City(c, at).x().get();
				const int32_t dy = static_cast<int32_t>(ty) - City(c, at).y().get();
				if (dy * dy + dx * dx < nearest) {
					city = at;
					nearest = dy * dy + dx * dx;
				}
			}
			if (city && x > row && x < row + step - 5) {
				if (pressed) {
					open_resource(c, g);
					return done(true);
				}
				if (TradeAdvisor(c, self).hover()[1].get() != row) {
					show_tip(c, 0x13c, self, TradeAdvisor(c, self).hover()[1], row, x, y, [&] {
						// Where the original's frame has it, below which the calls go.
						const uint32_t text = Frame(c).local<char[0x100]>(0x100).addr;
						civ3::crt::format(c, text, ::civ3::source_literals::str_two_texts.ptr().addr, civ3::crt::string_arg(c, trade_label(TradeAdvisor(c, self), TradeLabel::received_city_tip).addr), civ3::crt::string_arg(c, City(c, city).name().addr));
						return text;
					});
					city_cursor(c, 0x13c, self);
					pointer_sound(c);
				}
				return done(true);
			}
			row += step;
			nearest = 0x98967f;
		}
	}
	return done(false);
}

bool trade_explain_spare(rc::Cpu& c, uint32_t self, int32_t x, int32_t y, bool pressed) {
	const uint32_t spare = good_flags(c);
	const auto done = [&](bool said) {
		civ3::direct<civ3::crt::operator_delete>(c, spare);
		return said;
	};
	const auto count = [&](int32_t g) {
		return civ3::direct<civ3::players::count_resource_spare>(c,
			civ3::Player(c, me(c).addr), g);
	};
	const int32_t left = TradeAdvisor(c, self).spare_box().left().get();
	int32_t row = left + 0x46, total = 0;
	for (int32_t g = 0; g < the_scenario(c).resource_count().get(); ++g) {
		if (!count(g)) continue;
		Bytes(c, spare).at<uint8_t>(u32(g)) = 1;
		total += count(g);
	}
	const int32_t step = icon_step(total, TradeAdvisor(c, self).spare_box().right().get() - left, 0x46);
	for (int32_t g = 0; g < the_scenario(c).resource_count().get(); ++g) {
		if (!Bytes(c, spare).at<uint8_t>(u32(g)).get()) continue;
		// Each copy to spare a row; over one, the first other in the game
		// that buys the good of the player (a deal's item of kind 5 or 6)
		// and not yet passed in the row.
		bool passed[32] = {};
		for (int32_t k = 0; k < count(g); ++k) {
			for (int32_t q = 1; q < 32; ++q) {
				const Player them = player(c, u32(q));
				if (!(the_game(c).player_bits() & (1u << (u32(them.id()) & 31))) || q == civ3::the_main_screen(c).screen_player().get()) continue;
				if (!civ3::direct<civ3::players::trades_resource_with>(c,
					civ3::Player(c, them.addr), civ3::the_main_screen(c).screen_player().get()))
					continue;
				for (TripleNode node(c, them.lists()[u32(the_main_screen(c).screen_player())].head().get());
				     node; node = *node.next()) {
					const int32_t kind = node.item()[0];
					if ((kind != 5 && kind != 6) || node.item()[1] != g) continue;
					if (!passed[q] && x > row && x < row + step - 5) {
						if (pressed) open_resource(c, g);
						if (TradeAdvisor(c, self).hover()[2].get() != row) {
							show_tip(c, 0x148, self, TradeAdvisor(c, self).hover()[2], row, x, y, [&] {
								// Where the original's frame has it, below which the calls go.
								const uint32_t text = Frame(c).local<char[0x100]>(0x100).addr;
								const uint32_t good = the_scenario(c).resources()[u32(g)].name().addr;
								const uint32_t name = civ3::direct<civ3::players::civ_formal_name>(c,
									civ3::Player(c, them.addr)).addr;
								civ3::crt::format(c, text, ::source_literals::str_good_and_civ.ptr().addr,
									civ3::crt::string_arg(c, trade_label(TradeAdvisor(c, self), TradeLabel::resource_and_civ_tip).addr),
									civ3::crt::string_arg(c, good),
									civ3::crt::string_arg(c, name));
								return text;
							});
							pointer_sound(c);
						}
						city_cursor(c, 0x148, self);
						return done(true);
					}
					passed[q] = true;
				}
			}
			row += step;
		}
	}
	return done(false);
}

bool trade_explain_unused(rc::Cpu& c, uint32_t self, int32_t x, int32_t y, bool pressed) {
	const uint32_t offered = good_flags(c);
	const auto done = [&](bool said) {
		civ3::direct<civ3::crt::operator_delete>(c, offered);
		return said;
	};
	const auto count = [&](int32_t g) {
		return civ3::direct<civ3::players::count_resource_offers>(c,
			civ3::Player(c, me(c).addr), g);
	};
	const int32_t left = TradeAdvisor(c, self).unused_box().left().get();
	int32_t row = left + 0x46, total = 0;
	for (int32_t g = 0; g < the_scenario(c).resource_count().get(); ++g) {
		if (!count(g)) continue;
		Bytes(c, offered).at<uint8_t>(u32(g)) = 1;
		total += count(g);
	}
	const int32_t step = icon_step(total, TradeAdvisor(c, self).unused_box().right().get() - left, 0x46);
	for (int32_t g = 0; g < the_scenario(c).resource_count().get(); ++g) {
		if (!Bytes(c, offered).at<uint8_t>(u32(g)).get()) continue;
		// Each offer a row; over one, the first other in the game that the
		// player sells the good to (its deal's item of kind 5 or 6) not yet
		// passed, where as many as the row's number are passed in turn.
		bool passed[32] = {};
		for (int32_t k = 0; k < count(g);) {
			int32_t left_to_pass = ++k;
			for (int32_t q = 1; q < 32; ++q) {
				const Player them = player(c, u32(q));
				if (!(the_game(c).player_bits() & (1u << (u32(them.id()) & 31))) || q == civ3::the_main_screen(c).screen_player().get()) continue;
				if (!civ3::direct<civ3::players::trades_resource_with>(c,
					civ3::Player(c, me(c).addr), q)) continue;
				for (TripleNode node(c, me(c).lists()[u32(q)].head().get()); node; node = *node.next()) {
					const int32_t kind = node.item()[0];
					if ((kind != 5 && kind != 6) || node.item()[1] != g) continue;
					if (!passed[q] && x > row && x < row + step - 5) {
						if (pressed) open_resource(c, g);
						if (TradeAdvisor(c, self).hover()[3].get() != row) {
							show_tip(c, 0x150, self, TradeAdvisor(c, self).hover()[3], row, x, y, [&] {
								// Where the original's frame has it, below which the calls go.
								const uint32_t text = Frame(c).local<char[0x100]>(0x100).addr;
								const uint32_t good = the_scenario(c).resources()[u32(g)].name().addr;
								const uint32_t name = civ3::direct<civ3::players::civ_formal_name>(c,
									civ3::Player(c, them.addr)).addr;
								civ3::crt::format(c, text, ::source_literals::str_three_texts.ptr().addr,
									civ3::crt::string_arg(c, good),
									civ3::crt::string_arg(c, trade_label(TradeAdvisor(c, self), TradeLabel::location_separator).addr),
									civ3::crt::string_arg(c, name));
								return text;
							});
							pointer_sound(c);
						}
						city_cursor(c, 0x150, self);
						return done(true);
					}
					if (left_to_pass) {
						--left_to_pass;
						passed[q] = true;
					}
				}
			}
			row += step;
		}
	}
	return done(false);
}

bool trade_explain_city(rc::Cpu& c, uint32_t self, int32_t x, int32_t y, bool pressed) {
	// The rows of the player's cities off the network, past those scrolled
	// by, 0x2c apart: a row's top and its line's bottom.
	int32_t skip = TradeAdvisor(c, self).offset_unconnected().get();
	const UiRect first_box = TradeAdvisor(c, self).city_boxes()[0];
	int32_t top = first_box.top().get() + 5, bottom = first_box.top().get() + 0x25;
	for (int32_t k = 0; k <= the_city_list(c).last().get(); ++k) {
		const uint32_t city = city_at(c, k);
		if (!city || !mine(c, city) || reaches(c, city)) continue;
		if (skip) {
			--skip;
			continue;
		}
		if (y <= bottom - 0x16 || y >= bottom) {
			top += 0x2c;
			bottom += 0x2c;
			continue;
		}
		// Whether it is on its capital's landmass.
		const Map map = the_map(c);
		const auto tile_of = [&](uint32_t at) {
			const uint32_t tx = static_cast<uint16_t>(City(c, at).x().get()), ty = static_cast<uint16_t>(City(c, at).y().get());
			return map::tile(c, map, static_cast<int32_t>((u32(map.width() >> 1) * ty + (tx >> 1)) & 0xffff));
		};
		const Tile capital = tile_of(city_at(c, me(c).capital())), here = tile_of(city);
		const auto landmass = [&](Tile t) { return static_cast<int16_t>(::civ3::Tile(c, t.addr).get_landmass(c)); };
		const int16_t its = landmass(here);
		const bool shared = landmass(capital) == its;
		if (pressed) {
			civ3::direct<civ3::engine::tooltip_hide>(c);
			civ3::direct<civ3::ui::civilopedia_open>(c, civ3::the_civilopedia(c),
				::civ3::source_literals::str_gcon_trade.ptr().addr, 1);
			return true;
		}
		// Where the original's frame has it, below which the calls go.
		const uint32_t text = Frame(c).local<char[0x100]>(0x100).addr;
		civ3::crt::format(c, text, ::civ3::source_literals::str_four_texts.ptr().addr,
			civ3::crt::string_arg(c, trade_label(TradeAdvisor(c, self), TradeLabel::no_route_tip).addr),
			civ3::crt::string_arg(c, trade_label(TradeAdvisor(c, self), shared ? TradeLabel::same_landmass : TradeLabel::different_landmass).addr),
			civ3::crt::string_arg(c, trade_label(TradeAdvisor(c, self), TradeLabel::location_separator).addr),
			civ3::crt::string_arg(c, City(c, city).name().addr));
		if (TradeAdvisor(c, self).hover()[4].get() != top) {
			show_tip(c, 0x11c, self, TradeAdvisor(c, self).hover()[4], top, x, y, [&] { return text; });
			pointer_sound(c);
		}
		city_cursor(c, 0x11c, self);
		return true;
	}
	return false;
}

bool trade_explain_civ(rc::Cpu& c, uint32_t self, int32_t x, int32_t y, bool pressed) {
	// The tips' text, where the original's frame has it; the calls go below
	// its frame.
	constexpr uint32_t depth = 0x124;
	const uint32_t text = Frame(c).local<char[0x100]>(0x100).addr;
	const uint32_t capital = city_at(c, me(c).capital());
	// The box under the pointer of the eight, or -1, and who it shows (from
	// the list's first, or past those scrolled by).
	const auto box_at = [&]() -> int32_t {
		for (int32_t k = 0; k < 8; ++k) {
			if (inside(TradeAdvisor(c, self).civ_boxes()[u32(k)], x, y)) return k;
		}
		return -1;
	};
	const auto civ = [&](int32_t k) { return TradeAdvisor(c, self).civ_ids()[u32(k)].get(); };
	const int32_t k = box_at();
	const int32_t over = k == -1 ? -1 : civ(k);
	if (over != TradeAdvisor(c, self).hover()[0].get()) {
		TradeAdvisor(c, self).hover()[0] = over;
		if (over != -1 && direct<engine::feedback_on>(c)) direct<engine::feedback_play>(c, ::civ3::source_literals::str_mouseoverdoubleclick.ptr());
	}
	if (k != -1 && over > 0 && !routed(c, over)) {
		// Why there is no route: a war, an embargo either way, or the two
		// capitals' landmasses.
		const Player them = player(c, u32(over));
		const uint32_t theirs = city_at(c, them.capital());
		if (!theirs) return true;
		const auto noun = [&] { return civ3::direct<civ3::players::civ_noun>(c, civ3::Player(c, them.addr)).addr; };
		const auto arrow = [&] {
			civ3::direct_at<civ3::engine::window_set_cursor>(c, depth, civ3::Window(c, self), 0x7f00);
			TradeAdvisor(c, self).cursor_set() = 0;
		};
		if (me(c).at_war()[u32(over)]) {
			civ3::crt::format(c, text, ::source_literals::str_two_texts_exclaimed.ptr().addr, civ3::crt::string_arg(c, trade_label(TradeAdvisor(c, self), TradeLabel::war_tip).addr), civ3::crt::string_arg(c, noun()));
			arrow();
		} else if (me(c).embargoes()[u32(over)]) {
			civ3::crt::format(c, text, ::civ3::source_literals::str_two_texts.ptr().addr, civ3::crt::string_arg(c, trade_label(TradeAdvisor(c, self), TradeLabel::our_embargo_tip).addr), civ3::crt::string_arg(c, noun()));
			arrow();
		} else if (them.embargoes()[static_cast<uint32_t>(civ3::the_main_screen(c).screen_player().get())]) {
			civ3::crt::format(c, text, ::civ3::source_literals::str_two_texts.ptr().addr, civ3::crt::string_arg(c, noun()), civ3::crt::string_arg(c, trade_label(TradeAdvisor(c, self), TradeLabel::their_embargo_tip).addr));
			arrow();
		} else {
			const Map map = the_map(c);
			const auto tile_of = [&](uint32_t at) {
				const uint32_t tx = static_cast<uint16_t>(City(c, at).x().get()), ty = static_cast<uint16_t>(City(c, at).y().get());
				return map::tile(c, map, static_cast<int32_t>((u32(map.width() >> 1) * ty + (tx >> 1)) & 0xffff));
			};
			const Tile ours = tile_of(capital), there = tile_of(theirs);
			const auto landmass = [&](Tile t) { return static_cast<int16_t>(::civ3::Tile(c, t.addr).get_landmass(c)); };
			const int16_t our_landmass = landmass(ours);
			const bool shared = our_landmass == landmass(there);
			if (pressed) {
				civ3::direct<civ3::engine::tooltip_hide>(c);
				civ3::direct<civ3::ui::civilopedia_open>(c, civ3::the_civilopedia(c),
					::civ3::source_literals::str_gcon_trade.ptr().addr, 1);
				return true;
			}
			civ3::crt::format(c, text, ::civ3::source_literals::str_four_texts.ptr().addr,
				civ3::crt::string_arg(c, trade_label(TradeAdvisor(c, self), TradeLabel::no_route_tip).addr),
				civ3::crt::string_arg(c, trade_label(TradeAdvisor(c, self), shared ? TradeLabel::same_landmass : TradeLabel::different_landmass).addr),
				civ3::crt::string_arg(c, trade_label(TradeAdvisor(c, self), TradeLabel::location_separator).addr),
				civ3::crt::string_arg(c, City(c, theirs).name().addr));
			city_cursor(c, depth, self);
		}
		if (TradeAdvisor(c, self).hover()[6].get() == over || pressed) return true;
		show_tip(c, depth, self, TradeAdvisor(c, self).hover()[6], over, x, y, [&] { return text; });
		return true;
	}
	// One with a route: the goods it can sell the player, an icon's step
	// along.
	if (k == -1) return false;
	const int32_t other = civ(k + TradeAdvisor(c, self).offset_civs().get());
	if (other == -1 || !routed(c, other)) return false;
	const Player them = player(c, u32(other));
	const auto sells = [&](int32_t g) {
		return static_cast<uint8_t>(civ3::direct<civ3::players::can_export>(c, civ3::Player(c, them.addr),
			civ3::the_main_screen(c).screen_player().get(), g, true, 1, true)) != 0;
	};
	const UiRect first_box = TradeAdvisor(c, self).civ_boxes()[0];
	const int32_t left = first_box.left().get();
	int32_t total = 0;
	for (int32_t g = 0; g < the_scenario(c).resource_count().get(); ++g) total += sells(g);
	const int32_t step = icon_step(total, first_box.right().get() - left, 0x5a);
	int32_t row = left + 0x5a;
	for (int32_t g = 0; g < the_scenario(c).resource_count().get(); ++g) {
		if (!sells(g)) continue;
		if (x > row && x < row + step && TradeAdvisor(c, self).hover()[5].get() != row) {
			if (pressed) {
				open_resource(c, g);
				return true;
			}
			const uint32_t good = the_scenario(c).resources()[u32(g)].name().addr;
			const uint32_t name = civ3::direct<civ3::players::civ_formal_name>(c, civ3::Player(c, them.addr)).addr;
			civ3::crt::format(c, text, ::source_literals::str_good_and_civ.ptr().addr,
				civ3::crt::string_arg(c, trade_label(TradeAdvisor(c, self), TradeLabel::resource_and_civ_tip).addr),
				civ3::crt::string_arg(c, good),
				civ3::crt::string_arg(c, name));
			show_tip(c, depth, self, TradeAdvisor(c, self).hover()[5], row, x, y, [&] { return text; });
			city_cursor(c, depth, self);
		}
		row += step;
	}
	return true;
}

void trade_click(rc::Cpu& c, uint32_t self, int32_t x, int32_t y) {
	civ3::direct<civ3::ui::advisor_click>(c, civ3::Advisor(c, self), x, y);
	explain(c, self, x, y, 0);
}

void trade_right_click(rc::Cpu& c, uint32_t self, int32_t x, int32_t y) { explain(c, self, x, y, 1); }

namespace {

// `count` icons from x, squeezed to the box, each drawn by `draw` once
// shadowed and once over the shadows.
int32_t sum_goods(rc::Cpu& c, auto&& of) {
	int32_t total = 0;
	for (int32_t g = 0; g < the_scenario(c).resource_count().get(); ++g) total += of(u32(g));
	return total;
}

} // namespace

void trade_draw_received(rc::Cpu& c, uint32_t self) {
	const int32_t left = TradeAdvisor(c, self).received_box().left().get();
	append_guest(c, civ3::temp_str(c).addr, trade_label(TradeAdvisor(c, self), TradeLabel::received).addr);
	draw_temp(c, self, left + 0xf, TradeAdvisor(c, self).received_box().top().get() + 0x1d);
	clear_temp(c);
	const int32_t top = TradeAdvisor(c, self).received_box().top().get() + 10;
	const auto used = [&](uint32_t g) { return static_cast<uint8_t>(civ3::direct<civ3::players::uses_received_resource>(c,
		civ3::Player(c, me(c).addr), static_cast<int32_t>(g))) != 0; };
	const auto extra = [&](uint32_t g) { return static_cast<int32_t>(me(c).spare_resources()[g].get()); };
	const int32_t total = sum_goods(c, [&](uint32_t g) { return used(g) ? 1 + extra(g) : 0; });
	const int32_t step = icon_step(total, TradeAdvisor(c, self).received_box().right().get() - left, 0x46);
	int32_t x = left + 0x37;
	sum_goods(c, [&](uint32_t g) {
		if (used(g))
			for (int32_t k = 0; k < extra(g) + 1; ++k, x += step) draw_shadow(c, self, g, x, top);
		return 0;
	});
	x = left + 0x37;
	sum_goods(c, [&](uint32_t g) {
		if (used(g))
			for (int32_t k = 0; k < extra(g) + 1; ++k, x += step) {
				draw_icon(c, self, g, x, top);
				draw_shadow(c, self, g, x, top);
			}
		return 0;
	});
}

namespace {

// The spare and the unused goods' lists: the label, then a count of each,
// the second pass from the first box's left, as the original has it.
template <auto Counter>
void draw_counted(rc::Cpu& c, uint32_t self, UiRect box, TradeLabel text, int32_t label_y) {
	const int32_t left = box.left().get(), up = box.top().get();
	append_guest(c, civ3::temp_str(c).addr, trade_label(TradeAdvisor(c, self), text).addr);
	draw_temp(c, self, left + 0xf, up + label_y);
	clear_temp(c);
	const int32_t top = up + 5;
	const auto count = [&](uint32_t g) { return direct<Counter>(c, me(c), static_cast<int32_t>(g)); };
	const int32_t total = sum_goods(c, count);
	const int32_t step = icon_step(total, box.right().get() - left, 0x46);
	int32_t x = left + 0x37;
	sum_goods(c, [&](uint32_t g) {
		for (int32_t k = count(g); k > 0; --k, x += step) draw_shadow(c, self, g, x, top);
		return 0;
	});
	x = TradeAdvisor(c, self).received_box().left().get() + 0x37;
	sum_goods(c, [&](uint32_t g) {
		for (int32_t k = count(g); k > 0; --k, x += step) draw_icon(c, self, g, x, top);
		return 0;
	});
}

} // namespace

void trade_draw_spare(rc::Cpu& c, uint32_t self) { draw_counted<players::count_resource_spare>(c, self, TradeAdvisor(c, self).spare_box(), TradeLabel::spare, 0x19); }

void trade_draw_unused(rc::Cpu& c, uint32_t self) { draw_counted<players::count_resource_offers>(c, self, TradeAdvisor(c, self).unused_box(), TradeLabel::unused, 0x14); }

void trade_draw_city_goods(rc::Cpu& c, uint32_t self, uint32_t box, uint32_t city) {
	if (!city) return;
	const auto has = [&](uint32_t g) { return static_cast<uint8_t>(civ3::direct<civ3::cities::has_resource>(c,
		civ3::City(c, city), static_cast<int32_t>(g))) != 0; };
	const int32_t left = UiRect(c, box).left().get(), top = UiRect(c, box).top().get() - 4;
	const int32_t total = sum_goods(c, [&](uint32_t g) { return has(g) ? 1 : 0; });
	const int32_t step = icon_step(total, UiRect(c, box).right().get() - left, 0x5a);
	int32_t x = left + 0x5a;
	sum_goods(c, [&](uint32_t g) {
		if (has(g)) {
			draw_shadow(c, self, g, x, top);
			x += step;
		}
		return 0;
	});
	x = left + 0x5a;
	sum_goods(c, [&](uint32_t g) {
		if (has(g)) {
			draw_icon(c, self, g, x, top);
			x += step;
		}
		return 0;
	});
}

void trade_draw_civ(rc::Cpu& c, uint32_t self, uint32_t box, int32_t other) {
	const Player them = player(c, u32(other));
	const uint32_t font = civ3::ui::font_get_at(c, 0, 0xc, 0, 0).addr;
	civ3::direct<civ3::engine::surface_set_style0>(c, TradeAdvisor(c, self).advisor().form().surface(), 0x80000000, ~0u, 2, 2);
	clear_temp(c);
	append_guest(c, civ3::temp_str(c).addr, civ3::direct<civ3::players::civ_formal_name>(c, civ3::Player(c, them.addr)).addr);
	fit(c, self, 0x50);
	const int32_t left = UiRect(c, box).left().get(), up = UiRect(c, box).top().get();
	civ3::direct<civ3::engine::surface_draw_text_at>(c, TradeAdvisor(c, self).advisor().form().surface(),
		civ3::DrawingFont(c, font), civ3::temp_str(c).addr, u32(left + 10), u32(up + 0x11),
		static_cast<int32_t>(temp_length(c)));
	clear_temp(c);
	const auto sells = [&](uint32_t g) {
		return static_cast<uint8_t>(civ3::direct<civ3::players::can_export>(c, civ3::Player(c, them.addr),
			civ3::the_main_screen(c).screen_player().get(), static_cast<int32_t>(g), true, 1, true)) != 0;
	};
	const int32_t total = sum_goods(c, [&](uint32_t g) { return sells(g) ? 1 : 0; });
	const int32_t step = icon_step(total, UiRect(c, box).right().get() - left, 0x5a);
	int32_t x = left + 0x5a;
	sum_goods(c, [&](uint32_t g) {
		if (sells(g)) {
			draw_shadow(c, self, g, x, up - 7);
			x += step;
		}
		return 0;
	});
	x = left + 0x5a;
	sum_goods(c, [&](uint32_t g) {
		if (sells(g)) {
			draw_icon(c, self, g, x, up - 7);
			x += step;
		}
		return 0;
	});
}

void trade_move(rc::Cpu& c, uint32_t self, int32_t x, int32_t y) {
	civ3::direct<civ3::ui::advisor_mouse_move>(c, civ3::Advisor(c, self), x, y);
	const bool said = explain(c, self, x, y, 0);
	if (!said)
		for (uint32_t k = 0; k < 7; ++k) TradeAdvisor(c, self).hover()[k] = -1;
	const bool taken = static_cast<uint8_t>(civ3::direct<civ3::ui::advisors_hover_tabs>(c,
		civ3::the_advisors(c), x, y)) != 0;
	if (taken || said) return;
	civ3::direct<civ3::engine::tooltip_hide>(c);
	if (!TradeAdvisor(c, self).cursor_set().get()) return;
	civ3::direct<civ3::engine::window_set_cursor>(c, civ3::Window(c, self), 0x7f00);
	TradeAdvisor(c, self).cursor_set() = 0;
}

void trade_scrolled(rc::Cpu& c, uint32_t self, int32_t which, int32_t position) {
	const TradeAdvisor screen(c, self);
	switch (which) {
	case 0: screen.offset_civs() = position; break;
	case 1: screen.offset_unconnected() = position; break;
	case 2: screen.offset_connected() = position; break;
	}
	::civ3::Window(c, self).refresh(c);
}

void trade_double_click(rc::Cpu& c, uint32_t self, int32_t x, int32_t y) {
	const auto over = [&](uint32_t k) { return inside(TradeAdvisor(c, self).civ_boxes()[k], x, y); };
	const auto first = [&]() -> int32_t {
		for (uint32_t k = 0; k < 8; ++k)
			if (over(k)) return TradeAdvisor(c, self).civ_ids()[k].get();
		return -1;
	};
	for (uint32_t k = 0; k < 8; ++k) {
		if (!over(k)) continue;
		if (first() == -1 || civ3::net::net_globals::diplomacy_form_is_open(c).get()) continue;
		TradeAdvisor(c, self).busy() = 1;
		::civ3::Window(c, Window(c, self).parent().get()).close(c);
		civ3::direct<civ3::ui::diplomacy_form_do_diplomacy>(c, the_diplomacy_form(c), -1,
			0, first(), 1, 0, 0, 0, 0);
		TradeAdvisor(c, self).busy() = 0;
	}
}

void trade_wheel(rc::Cpu& c, uint32_t self, int32_t delta, int32_t x, int32_t y) {
	civ3::direct<civ3::engine::tooltip_hide>(c);
	const int32_t d = delta > 0 ? -1 : delta < 0 ? 1 : 0;
	if (y > 0x299 || y < 0x157) return;
	if (x >= 0 && x <= 0xf4) {
		const int32_t count = count_cities(c, true), to = TradeAdvisor(c, self).offset_connected().get() + d;
		if (to < 0 || to > count - 0x13) return;
		TradeAdvisor(c, self).offset_connected() = to;
		::civ3::Window(c, self).refresh(c);
	} else if (x >= 0x100 && x <= 0x216) {
		// The count is of the cities on the network here too, and the limit
		// tests where the list was.
		const int32_t count = count_cities(c, true), now = TradeAdvisor(c, self).offset_unconnected().get();
		if (now + d < 0 || now > count - 7) return;
		TradeAdvisor(c, self).offset_unconnected() = now + d;
		::civ3::Window(c, self).refresh(c);
	} else if (x >= 0x22c && x <= 0x3c0) {
		if (TradeAdvisor(c, self).offset_civs().get() + d < 0) return;
		const auto routes = [&] { return static_cast<int32_t>(direct<trade_count_routed>(c, self)); };
		const auto none = [&] { return static_cast<int32_t>(direct<trade_count_no_route>(c, self)); };
		const int32_t a = routes() < 1 ? routes() : 1;
		const int32_t b = none() < 1 ? none() : 1;
		const int32_t partners = count_trades(c);
		const int32_t to = TradeAdvisor(c, self).offset_civs().get() + d;
		const int32_t n = none();
		const int32_t r = routes();
		if (to > b + a + n + partners + r - 7) return;
		TradeAdvisor(c, self).offset_civs() = to;
		::civ3::Window(c, self).refresh(c);
	}
}

uint8_t trade_busy(rc::Cpu& c, uint32_t self) { return TradeAdvisor(c, self).busy().get(); }

// The advisors' base, a button (0x22e8), its regions' table (0x2b2c) and
// three scroll bars, and its vtables; the six dwords at 0x22c8 none.
namespace {
constexpr uint32_t trade_button_at = 0x22e8, trade_table_at = 0x2b2c, trade_bars[3] = {0x2b8c, 0x3f4c, 0x530c};
} // namespace
uint32_t trade_construct(rc::Cpu& c, uint32_t self) {
	construct_advisor_base(c, self);
	construct_button(c, self + trade_button_at);
	construct_table(c, self + trade_table_at);
	for (const uint32_t at : trade_bars) construct_scroll_bar(c, self + at);
	for (uint32_t k = 1; k < 7; ++k) TradeAdvisor(c, self).hover()[k] = -1;
	set_form_vtables(civ3::Form(c, self), CIV3_VTABLE(trade_advisor_vtable), CIV3_VTABLE(trade_advisor_part_vtable));
	return self;
}
void trade_destruct(rc::Cpu& c, uint32_t self) {
	set_form_vtables(civ3::Form(c, self), CIV3_VTABLE(trade_advisor_vtable), CIV3_VTABLE(trade_advisor_part_vtable));
	for (int k = 2; k >= 0; --k) destruct_scroll_bar<true>(c, self + trade_bars[k]);
	destruct_table(c, self + trade_table_at);
	destruct_button_inline(c, self + trade_button_at);
	destruct_advisor_base(c, self);
}

// The trade advisor's words' parameters (trade_advisor_advice): each counts
// what it speaks of, and of those names the one that rand picks (among the
// count's low 16 bits). Their `this` is the trade advisor, which they do
// not read.
namespace {
Player screen_player_of(rc::Cpu& c) { return player(c, static_cast<uint32_t>(civ3::the_main_screen(c).screen_player().get())); }
uint32_t pick(rc::Cpu& c, uint32_t count) {
	const uint32_t n = count & 0xffff;
	return n ? static_cast<uint32_t>(static_cast<int32_t>(civ3::direct<civ3::crt::rand>(c)) % static_cast<int32_t>(n)) & 0xffff : 0;
}
void param_text(rc::Cpu& c, uint32_t index, uint32_t text) { civ3::direct<civ3::engine::text_param_string>(c, index,
	text, -1, -1); }
// Whether a player is in the game and played by a person.
bool human_in_game(rc::Cpu& c, int32_t p, bool in_game_first) {
	const Game game = the_game(c);
	const uint32_t bit = 1u << (static_cast<uint32_t>(player(c, static_cast<uint32_t>(p)).id().get()) & 31);
	return in_game_first ? (game.player_bits() & bit) && (game.human_players() & bit)
	                     : (game.human_players() & bit) && (game.player_bits() & bit);
}
} // namespace

// TRADEADVICEMORE's good (0x005af690): one the screen player has
// (players::imports_resource) and none of to spare. Whether there is one.
bool trade_advisor_more_advice(rc::Cpu& c, uint32_t) {
	const int32_t goods = static_cast<int32_t>(static_cast<uint32_t>(civ3::the_scenario(c).resource_count().get()));
	const auto wanted = [&](int32_t g) {
		const Player me = screen_player_of(c);
		return direct<players::imports_resource>(c, me, g) && !me.spare_resources()[static_cast<uint32_t>(g)];
	};
	uint32_t count = 0;
	for (int32_t g = 0; g < goods; ++g)
		if (wanted(g)) ++count;
	if (!count) return false;
	uint32_t k = pick(c, count);
	for (int32_t g = 0; g < goods; ++g) {
		if (!wanted(g)) continue;
		if (!k) {
			param_text(c, 0, the_scenario(c).resources()[u32(g)].name().addr);
			return true;
		}
		--k;
	}
	return true;
}

// TRADEADVICEROUTE's civilization (0x005af7b0): one played by a person, in
// the game and in contact, that the screen player has no trade route to.
// The pick walks the players from 1, the count from 0, as the original's
// two loops do. Whether there is one.
bool trade_advisor_route_advice(rc::Cpu& c, uint32_t) {
	const auto candidate = [&](int32_t j) {
		const Game game = the_game(c);
		const uint32_t bit = 1u << (static_cast<uint32_t>(player(c, static_cast<uint32_t>(j)).id().get()) & 31);
		const int32_t me = civ3::the_main_screen(c).screen_player().get();
		if (!(game.human_players() & bit) || j == me || !(game.player_bits() & bit)) return false;
		if (!(player(c, static_cast<uint32_t>(me)).contact()[static_cast<uint32_t>(j)] & Player::has_contact)) return false;
		return !direct<players::trade_route_to>(c, player(c, static_cast<uint32_t>(me)), j, true);
	};
	uint32_t count = 0;
	for (int32_t j = 0; j < 32; ++j)
		if (candidate(j)) ++count;
	if (!count) return false;
	uint32_t k = pick(c, count);
	for (int32_t j = 1; j < 32; ++j) {
		if (!candidate(j)) continue;
		if (!k) {
			param_text(c, 0, direct<players::civ_noun>(c, player(c, static_cast<uint32_t>(j))).addr);
			return true;
		}
		--k;
	}
	return true;
}

// TRADEADVICEEMBARGO's two civilizations (0x005af920): one the screen
// player is at war with (its formal name the second parameter) and one it
// may sign an embargo with that one against (players::can_sign_embargo,
// its noun the first), both played by people and in the game. Whether
// there is such a pair.
bool trade_advisor_embargo_advice(rc::Cpu& c, uint32_t) {
	const auto me = [&] { return civ3::the_main_screen(c).screen_player().get(); };
	const auto enemy = [&](int32_t i) {
		return i != me() && human_in_game(c, i, true) && player(c, static_cast<uint32_t>(me())).at_war()[static_cast<uint32_t>(i)];
	};
	const auto partner = [&](int32_t i, int32_t j) {
		return i != j && j != me() && human_in_game(c, j, false) &&
		       direct<players::can_sign_embargo>(c, player(c, static_cast<uint32_t>(me())), i, j, false);
	};
	uint32_t count = 0;
	for (int32_t i = 0; i < 32; ++i)
		if (enemy(i))
			for (int32_t j = 0; j < 32; ++j)
				if (partner(i, j)) ++count;
	if (!count) return false;
	uint32_t k = pick(c, count);
	for (int32_t i = 0; i < 32; ++i) {
		if (!enemy(i)) continue;
		for (int32_t j = 0; j < 32; ++j) {
			if (!partner(i, j)) continue;
			if (!k) {
				param_text(c, 0, direct<players::civ_noun>(c, player(c, static_cast<uint32_t>(j))).addr);
				param_text(c, 1, direct<players::civ_formal_name>(c, player(c, static_cast<uint32_t>(i))).addr);
				return true;
			}
			--k;
		}
	}
	return true;
}

// TRADEADVICEWEHAVENOTHING's condition (0x005afb80): the screen player has
// none of the goods.
bool trade_advisor_has_nothing(rc::Cpu& c, uint32_t) {
	const int32_t goods = static_cast<int32_t>(static_cast<uint32_t>(civ3::the_scenario(c).resource_count().get()));
	bool none = true;
	for (int32_t g = 0; g < goods; ++g)
		if (direct<players::imports_resource>(c, screen_player_of(c), g)) none = false;
	return none;
}

// The copies of a good `player` has to spare for `other` (0x005afcd0): its
// spare count, where it has the good and may export it to the other.
uint32_t trade_net_resource_amount(rc::Cpu& c, uint32_t, int32_t good, int32_t from, int32_t to) {
	const Player p = player(c, static_cast<uint32_t>(from));
	if (!direct<players::imports_resource>(c, p, good)) return 0;
	if (!direct<players::can_export>(c, p, to, good, true, 1, true)) return 0;
	return p.spare_resources()[static_cast<uint32_t>(good)];
}

uint32_t trade_delete(rc::Cpu& c, uint32_t self, uint32_t flags) {
	direct<trade_destruct>(c, self);
	if (flags & 1) civ3::direct<civ3::crt::operator_delete>(c, self);
	return self;
}

uint32_t trade_delete_from_surface(rc::Cpu& c, uint32_t surface, uint32_t flags) {
	return trade_delete(c, Form::from_surface(Surface(c, surface)).addr, flags);
}

} // namespace civ3::ui

CIV3_ADAPTER(trade_explain_received, civ3::ui::trade_explain_received);
CIV3_ADAPTER(trade_explain_spare, civ3::ui::trade_explain_spare);
CIV3_ADAPTER(trade_explain_unused, civ3::ui::trade_explain_unused);
CIV3_ADAPTER(trade_explain_city, civ3::ui::trade_explain_city);
CIV3_ADAPTER(trade_explain_civ, civ3::ui::trade_explain_civ);
CIV3_ADAPTER(trade_count_routed, civ3::ui::trade_count_routed);
CIV3_ADAPTER(trade_count_no_route, civ3::ui::trade_count_no_route);
CIV3_ADAPTER(trade_advisor_more_advice, civ3::ui::trade_advisor_more_advice);
CIV3_ADAPTER(trade_advisor_route_advice, civ3::ui::trade_advisor_route_advice);
CIV3_ADAPTER(trade_advisor_embargo_advice, civ3::ui::trade_advisor_embargo_advice);
CIV3_ADAPTER(trade_advisor_has_nothing, civ3::ui::trade_advisor_has_nothing);
CIV3_ADAPTER(trade_net_resource_amount, civ3::ui::trade_net_resource_amount);
CIV3_ADAPTER(trade_construct, civ3::ui::trade_construct);
CIV3_ADAPTER(trade_destruct, civ3::ui::trade_destruct);
CIV3_ADAPTER(trade_reset, civ3::ui::trade_reset);
CIV3_ADAPTER(trade_button, civ3::ui::trade_button);
CIV3_ADAPTER(trade_arrange, civ3::ui::trade_arrange);
CIV3_ADAPTER(trade_paint, civ3::ui::trade_paint);
CIV3_ADAPTER(trade_draw_heading, civ3::ui::trade_draw_heading);
CIV3_ADAPTER(trade_draw_resources, civ3::ui::trade_draw_resources);
CIV3_ADAPTER(trade_draw_connected, civ3::ui::trade_draw_connected);
CIV3_ADAPTER(trade_draw_unconnected, civ3::ui::trade_draw_unconnected);
CIV3_ADAPTER(trade_draw_civs, civ3::ui::trade_draw_civs);
CIV3_ADAPTER(trade_click, civ3::ui::trade_click);
CIV3_ADAPTER(trade_right_click, civ3::ui::trade_right_click);
CIV3_ADAPTER(trade_draw_received, civ3::ui::trade_draw_received);
CIV3_ADAPTER(trade_draw_spare, civ3::ui::trade_draw_spare);
CIV3_ADAPTER(trade_draw_unused, civ3::ui::trade_draw_unused);
CIV3_ADAPTER(trade_draw_city_goods, civ3::ui::trade_draw_city_goods);
CIV3_ADAPTER(trade_draw_civ, civ3::ui::trade_draw_civ);
CIV3_ADAPTER(trade_move, civ3::ui::trade_move);
CIV3_ADAPTER(trade_scrolled, civ3::ui::trade_scrolled);
CIV3_ADAPTER(trade_double_click, civ3::ui::trade_double_click);
CIV3_ADAPTER(trade_wheel, civ3::ui::trade_wheel);
CIV3_ADAPTER(trade_busy, civ3::ui::trade_busy);
CIV3_ADAPTER(trade_delete, civ3::ui::trade_delete);
CIV3_ADAPTER(trade_delete_from_surface, civ3::ui::trade_delete_from_surface);
