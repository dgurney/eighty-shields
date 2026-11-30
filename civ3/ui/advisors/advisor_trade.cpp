// The trade advisor (civ3/include/civ3/ui/advisor_trade.h).

#include "civ3/engine/startup.h"
#include "civ3/engine/state.h"
#include "civ3/net/layer_globals.h"
#include "civ3/ui/front_end.h"
#include "civ3/ui/art_assets.h"
#include "civ3/engine/window.h"
#include "civ3/guest/global.h"
#include "civ3/engine/window_graphics.h"
#include "civ3/ui/ui_styles.h"
#include "civ3/engine/text.h"
#include "civ3/engine/files.h"
#include "civ3/engine/drawing.h"
#include "civ3/engine/snippets.h"
#include "civ3/engine/sprites.h"
#include "civ3/ui/scroll_bar.h"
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
#include "civ3/source_literals.h"
#include "civ3/ui/source_literals.h"
#include "civ3/guest/override.h"
#include "civ3/raw.h"
#include "civ3/text.h"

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
#include "civ3/game/state.h"
#include "civ3/ui/state.h"
#include <string>

#include <cstring>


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

civ3::FixedString<0x104>& trade_label(TradeAdvisor* trade, TradeLabel label) {
	return trade->labels[static_cast<int32_t>(label)];
}

bool inside(UiRect* box, int32_t x, int32_t y) {
	return x >= box->left && x <= box->right && y <= box->bottom && y >= box->top;
}

Player* me() { return player(static_cast<uint32_t>(civ3::the_main_screen().screen_player)); }

void clear_temp() { civ3::temp_str()[0] = 0; }

template <size_t N> void append(FixedString<N>& to, const char* text) { to.append(text); }
template <size_t N> void append_guest(FixedString<N>& to, char* from) { to.append(cstr::view(from)); }

// The advisor's colours are RGB555's: the originals ask jgl's IsRGB565 (slot
// 0xb4) for each, even for black, which answers 0 (jgl/include/jgl/surface.h,
// SurfaceFormat).

// A font of the size, on the surface, its text black.
void small_font(TradeAdvisor* self, uint32_t size) {
	DrawingFont* font = civ3::ui::font_get(size, 0);
	civ3::engine::surface_set_font(self, font, nullptr, nullptr, nullptr);
	civ3::engine::surface_set_style0(self, 0x80000000, ~0u, 2, 2);
}

// The lists' headings' colour.
void red_text(TradeAdvisor* self) {
	const uint32_t colour = 0x80007464;
	civ3::engine::surface_set_style0(self, colour, ~0u, 2, 2);
}

void draw_temp(TradeAdvisor* self, int32_t x, int32_t y) {
	civ3::engine::surface_draw_text(self, civ3::temp_str().ptr(), static_cast<uint32_t>(x), static_cast<uint32_t>(y), static_cast<int32_t>(civ3::temp_str().size()));
}

// The temporary text cut until it is no wider than `room`, four characters
// at a time for "...".
void fit(TradeAdvisor* self, int32_t room) {
	auto wide = static_cast<int32_t>(civ3::engine::surface_text_width(self, civ3::temp_str().ptr()));
	while (wide > room) {
		civ3::temp_str().data()[static_cast<int32_t>(civ3::temp_str().size()) - 4] = 0;
		append(civ3::temp_str(), "...");
		wide = static_cast<int32_t>(civ3::engine::surface_text_width(self, civ3::temp_str().ptr()));
	}
}

// How far apart `count` icons go in `room`: a 36 pixels' icon, squeezed.
int32_t icon_step(int32_t count, int32_t width, int32_t inset) {
	if (count < 2 || count * 0x24 <= width - inset) return 0x24;
	const int32_t step = (width - inset - 0x24) / (count - 1);
	return step < 1 ? 1 : step > 0x24 ? 0x24 : step;
}

Sprite* good_icon(uint32_t good, uint32_t style) {
	biq::Resource* resource = &the_scenario().resources[good];
	return the_map_renderer().resource_sprite(resource->icon, static_cast<uint8_t>(style) != 0);
}

void draw_shadow(TradeAdvisor* self, uint32_t good, int32_t x, int32_t y) {
	uint16_t* const shade = resource_shade();
	civ3::engine::sprite_draw_shaded(good_icon(good, 1), self, static_cast<uint32_t>(x), static_cast<uint32_t>(y), shade, nullptr);
}

void draw_icon(TradeAdvisor* self, uint32_t good, int32_t x, int32_t y) {
	civ3::engine::sprite_draw(good_icon(good, 0), self, static_cast<uint32_t>(x), static_cast<uint32_t>(y), nullptr);
}

// A city of the list at `k`, or 0.
City* city_at(int32_t id) { return static_cast<City*>(the_city_list().object(id)); }

bool reaches(City* city) { return static_cast<uint8_t>(city->reaches_capital()) != 0; }
bool mine(City* city) { return city->owner == static_cast<uint32_t>(civ3::the_main_screen().screen_player); }

// The screen's player's cities that do or don't reach its capital.
int32_t count_cities(bool connected) {
	int32_t count = 0;
	for (int32_t k = 0; k <= the_city_list().last; ++k) {
		City* city = city_at(k);
		if (city && mine(city) && reaches(city) == connected) ++count;
	}
	return count;
}

// The players, from 1, in the game and not the screen's.
template <class Fn> void each_other(Fn&& fn) {
	for (int32_t p = 1; p < 32; ++p) {
		if (p == civ3::the_main_screen().screen_player) continue;
		if (!(the_game().player_bits & (1u << (player(p)->id & 31)))) continue;
		fn(p);
	}
}

bool trades(int32_t p) {
	return static_cast<uint8_t>(me()->trades_resource_with(p)) != 0;
}

bool routed(int32_t p) {
	return static_cast<uint8_t>(me()->trade_route_to(p, true)) != 0;
}

// A civilization the screen may list: one the player has met, or any
// where the debug bits' 4 is set outside a network game.
bool listed(int32_t p) {
	if (me()->contact[p] & 1) return true;
	return !static_cast<uint8_t>(civ3::net::is_multiplayer()) && (the_game().debug_bits & 4) == 4;
}

// The civilizations listed that trade no resource with the player, with a
// route to them (or without).
int32_t count_untraded(bool with_route) {
	int32_t n = 0;
	each_other([&](int32_t p) {
		if (listed(p) && !trades(p) && routed(p) == with_route) ++n;
	});
	return n;
}

int32_t count_trades() {
	int32_t count = 0;
	each_other([&](int32_t p) { count += trades(p); });
	return count;
}

void show_scroll(ScrollBar* bar, int32_t over, int32_t& position) {
	bar->set_range(0, over);
	bar->set_position(position);
	bar->open(0);
}

} // namespace
} // namespace civ3::ui

void civ3::TradeAdvisor::advisor_screen_made() {
	TradeAdvisor* self = this;
	TradeAdvisor* trade = self;
	trade->tip_text[0] = 0;
	self->cursor_set = 0;
	self->busy = 0;
	trade->said_at = 0;
	trade->faded_at = 0;
	trade->fade = 0;
	trade->fading = 0;
	for (uint32_t k = 0; k < std::size(trade->labels); ++k) trade->labels[k][0] = 0;
	self->hover[0] = -1;
	const auto box = [](UiRect* rect, int32_t l, int32_t t, int32_t r, int32_t b) {
		rect->left = l;
		rect->top = t;
		rect->right = r;
		rect->bottom = b;
	};
	box(&trade->received_box, 0x54, 0x6c, 0x315, 0xac);
	box(&trade->spare_box, 0x54, 0xac, 0x315, 0xec);
	box(&trade->unused_box, 0x54, 0xec, 0x315, 300);
	RegionMap* regions = &trade->regions;
	for (int32_t k = 0, y = 0x16b; k < 7; ++k, y += 0x2c) {
		box(&trade->city_boxes[k], 0x10e, y, 0x214, y + 0x2c);
		civ3::ui::region_map_add(regions, k, 0, 0x10e, y, 0x106, 0x2c, static_cast<const char*>(nullptr));
	}
	for (int32_t k = 0, y = 0x13f; k < 8; ++k, y += 0x2c) {
		box(&trade->civ_boxes[k], 0x243, y, 0x3b7, y + 0x2c);
		civ3::ui::region_map_add(regions, k + 7, 0, 0x243, y, 0x174, 0x2c, static_cast<const char*>(nullptr));
	}
	trade->label_font = civ3::ui::font_get(0xc, 0);
	self->offset_unconnected = 0;
	self->offset_connected = 0;
	trade->unknown_22e0 = 0;
	for (uint32_t k = 0; k < 0x23; ++k) self->civ_ids[k] = -1;
	civ3::ui::scroll_bar_defaults_small();
	const auto create_bar = [&](ScrollBar* bar, int32_t x, int32_t id) {
		bar->create(x, 0x157, 10, 0x142, static_cast<Window*>(self), id, 0);
		bar->close();
	};
	create_bar(&trade->scroll_civs, 0x3c0, 0);
	create_bar(&trade->scroll_cities, 0x216, 1);
	create_bar(&trade->scroll_connected, 0xf4, 2);
	Button* close = &trade->close;
	close->create_button(nullptr, 10, 0x3b8, 0x2ce, 0x48, 0x30, self, 0u);
	for (uint32_t k = 0; k < std::size(close->images); ++k) close->images[k] = &civ3::advisor_close_sprites()[k];
	close->close();
}

void civ3::TradeAdvisor::button(int32_t id) {
	Window* self = this;
	if (id == 10) self->parent->invoke_button(0);
}

int32_t civ3::TradeAdvisor::count_routed() { return ui::count_untraded(true); }
int32_t civ3::TradeAdvisor::count_no_route() { return ui::count_untraded(false); }

void civ3::TradeAdvisor::arrange() {
	TradeAdvisor* self = this;
	TradeAdvisor* trade = self;
	const int32_t partners = ui::count_trades();
	const auto routes = static_cast<int32_t>(self->count_routed());
	const auto none = static_cast<int32_t>(self->count_no_route());
	const int32_t lines = (routes > 0 ? 1 : routes) + partners + none + routes;
	if (lines < 8)
		trade->scroll_civs.close();
	else
		ui::show_scroll(&trade->scroll_civs, lines - 7, trade->offset_civs);
	if (const int32_t n = ui::count_cities(false); n > 7)
		ui::show_scroll(&trade->scroll_cities, n - 7, trade->offset_unconnected);
	else
		trade->scroll_cities.close();
	if (const int32_t n = ui::count_cities(true); n > 0x13)
		ui::show_scroll(&trade->scroll_connected, n - 0x13, trade->offset_connected);
	else
		trade->scroll_connected.close();
}

void civ3::TradeAdvisor::paint() {
	TradeAdvisor* self = this;
	Form* form = self;
	engine::WindowSurface* own = static_cast<engine::WindowSurface*>(form->jgl_surface);
	engine::form_clear(form, own ? own->get_clear_colour() : 0xff);
	Surface* back = &the_advisors();
	engine::WindowSurface* picture = static_cast<engine::WindowSurface*>(back->jgl_surface);
	const uint32_t h = picture ? picture->get_height() : 0;
	const uint32_t w = picture ? picture->get_width() : 0;
	civ3::engine::surface_copy_same_area(back, self, 0x42, 0, w - 0x42, h);
	self->draw_heading();
	self->draw_resources();
	self->draw_connected();
	self->draw_unconnected();
	self->draw_civs();
	self->arrange();
	static_cast<civ3::Advisor*>(self)->Advisor::paint();
}

void civ3::TradeAdvisor::draw_heading() {
	TradeAdvisor* self = this;
	// The heading's rectangle, where the original's frame has it.
	Clip rect_storage{};
	Clip* rect = &rect_storage;
	DrawingFont* font = civ3::ui::font_get(0x18, 0);
	civ3::engine::surface_set_font(self, font, nullptr, nullptr, nullptr);
	civ3::engine::surface_set_style0(self, 0x80000000, ~0u, 2, 2);
	ui::clear_temp();
	ui::append_guest(civ3::temp_str(), trade_label(self, ui::TradeLabel::heading).ptr());
	rect->left = 0xf7;
	rect->top = 0x15;
	rect->right = 0x309;
	rect->bottom = 0x2f;
	civ3::engine::text_spread(civ3::temp_str().ptr(), 0x104, 0x20, 2);
	Surface* back = &the_advisors();
	engine::WindowSurface* picture = static_cast<engine::WindowSurface*>(back->jgl_surface);
	const uint32_t w = picture ? picture->get_width() : 0;
	civ3::engine::surface_copy_same_area(back, self, 0, 0x15, w, 0x1a);
	civ3::engine::surface_draw_text_in_rect(self, civ3::temp_str().ptr(), rect, static_cast<int32_t>(civ3::temp_str().size()));
}

void civ3::TradeAdvisor::draw_resources() {
	TradeAdvisor* self = this;
	ui::small_font(self, 0xc);
	ui::clear_temp();
	ui::append_guest(civ3::temp_str(), ui::me()->civ_formal_name());
	ui::append(civ3::temp_str(), " - ");
	ui::append_guest(civ3::temp_str(), trade_label(self, ui::TradeLabel::line_list).ptr());
	ui::draw_temp(self, self->received_box.left + 0xf, self->received_box.top - 0xf);
	ui::clear_temp();
	self->draw_received();
	self->draw_spare();
	self->draw_unused();
}

void civ3::TradeAdvisor::draw_connected() {
	TradeAdvisor* self = this;
	DrawingFont* font = civ3::ui::font_get(0xc, 0);
	civ3::engine::surface_set_font(self, font, nullptr, nullptr, nullptr);
	const uint32_t colour = 0x80000de5;
	civ3::engine::surface_set_style0(self, colour, ~0u, 2, 2);
	ui::clear_temp();
	ui::append_guest(civ3::temp_str(), trade_label(self, ui::TradeLabel::connected).ptr());
	ui::draw_temp(self, 0x60, 0x151);
	ui::clear_temp();
	auto skip = self->offset_connected;
	int32_t y = 0x16f, shown = 0;
	for (int32_t k = 0; k <= the_city_list().last; ++k) {
		City* city = ui::city_at(k);
		if (!city || !ui::mine(city) || !ui::reaches(city)) continue;
		if (skip) {
			--skip;
			continue;
		}
		if (shown > 0x12) return;
		ui::append_guest(civ3::temp_str(), city->name.ptr());
		ui::fit(self, 0xa0);
		ui::draw_temp(self, 0x60, y);
		y += 0x10;
		++shown;
		ui::clear_temp();
	}
}

void civ3::TradeAdvisor::draw_unconnected() {
	TradeAdvisor* self = this;
	auto skip = self->offset_unconnected;
	ui::small_font(self, 0xc);
	ui::clear_temp();
	ui::red_text(self);
	ui::append(civ3::temp_str(), " ");
	ui::append_guest(civ3::temp_str(), trade_label(self, ui::TradeLabel::unconnected).ptr());
	ui::draw_temp(self, 0x123, 0x151);
	civ3::engine::surface_text_width(self, civ3::temp_str().ptr());
	ui::clear_temp();
	int32_t shown = 0;
	for (int32_t k = 0; k <= the_city_list().last; ++k) {
		City* city = ui::city_at(k);
		if (!city || !ui::mine(city) || ui::reaches(city)) continue;
		if (skip) {
			--skip;
			continue;
		}
		if (shown < 7) {
			UiRect* box = &self->city_boxes[shown];
			ui::append_guest(civ3::temp_str(), city->name.ptr());
			ui::fit(self, 0x50);
			ui::draw_temp(self, box->left + 0xf, box->top + 0x11);
			ui::clear_temp();
			self->draw_city_goods(box, city);
		}
		++shown;
	}
}

void civ3::TradeAdvisor::draw_civs() {
	TradeAdvisor* self = this;
	auto skip = self->offset_civs;
	for (uint32_t k = 0; k < 0x23; ++k) self->civ_ids[k] = -1;
	ui::small_font(self, 0xc);
	ui::clear_temp();
	const int32_t partners = ui::count_trades();
	const auto routes = static_cast<int32_t>(self->count_routed());
	const auto none = static_cast<int32_t>(self->count_no_route());
	TradeAdvisor* trade = self;
	const auto label = [&](ui::TradeLabel text, int32_t n) {
		UiRect* box = &trade->civ_boxes[n];
		ui::append_guest(civ3::temp_str(), trade_label(trade, text).ptr());
		ui::draw_temp(self, box->left + 10, box->top + 0x11);
	};
	const auto black = [&] {
		civ3::engine::surface_set_style0(self, 0x80000000, ~0u, 2, 2);
	};
	if (partners == 0 && routes == 0 && none == 0) {
		label(ui::TradeLabel::no_partners, 0);
		ui::clear_temp();
	}
	int32_t n = 0;
	if (partners > 0 || routes > 0) {
		if (skip == 0) {
			ui::red_text(self);
			label(ui::TradeLabel::trading, 0);
			n = 1;
			black();
		} else {
			--skip;
		}
	}
	// A civilization listed: one the player has met, or any in debug mode.
	const auto pass = [&](auto&& wanted) {
		ui::each_other([&](int32_t p) {
			if (!ui::listed(p)) return;
			if (n >= 8 || !wanted(p)) return;
			if (skip) {
				--skip;
				return;
			}
			self->draw_civ(&trade->civ_boxes[n], p);
			self->civ_ids[n] = p;
			++n;
		});
	};
	pass([&](int32_t p) { return ui::trades(p); });
	pass([&](int32_t p) { return ui::routed(p) && !ui::trades(p); });
	if (n < 8 && none > 0) {
		ui::red_text(self);
		label(ui::TradeLabel::no_route_heading, n);
		++n;
		black();
	}
	pass([&](int32_t p) { return !ui::routed(p); });
}

namespace civ3::ui {
namespace {

// Each area under the point told of it, with `pressed`; what the last says.
bool explain(TradeAdvisor* self, int32_t x, int32_t y, uint32_t pressed) {
	TradeAdvisor* screen = self;
	bool said = false;
	if (inside(&screen->received_box, x, y)) said = self->explain_received(x, y, pressed != 0);
	if (inside(&screen->spare_box, x, y)) said = self->explain_spare(x, y, pressed != 0);
	if (inside(&screen->unused_box, x, y)) said = self->explain_unused(x, y, pressed != 0);
	for (uint32_t k = 0; k < 8; ++k)
		if (inside(&screen->city_boxes[k], x, y)) said = self->explain_city(x, y, pressed != 0);
	for (uint32_t k = 0; k < 8; ++k)
		if (inside(&screen->civ_boxes[k], x, y)) said = self->explain_civ(x, y, pressed != 0);
	return said;
}

} // namespace
} // namespace civ3::ui

namespace civ3::ui {
namespace {

// What an explanation shows: its tip's rectangle and text, and the label it
// starts with.

// The Civilopedia opened at a resource's entry, the tip hidden first.
void open_resource(int32_t good) {
	civ3::engine::tooltip_hide();
	const int32_t section = resource_pedia_section(good);
	const uint32_t link = static_cast<uint32_t>(the_civilopedia().linked_entry(good, section));
	the_civilopedia().show_entry(static_cast<int32_t>(link), 1);
}

// The tip of the item under the pointer at (x, y), its rectangle
// invalidated, then the text `text` makes (sprintf's, in the caller's
// frame, whose address it gives), its row kept at `kept`; the calls go
// below the caller's frame, `depth`, which may hold the text.
template <class Text>
void show_tip(TradeAdvisor* self, int32_t& kept, int32_t row, int32_t x, int32_t y, Text&& text) {
	TradeAdvisor* trade = self;
	UiRect* rect = &trade->tip_rect;
	rect->left = x - 0x14;
	rect->top = y;
	rect->right = x;
	rect->bottom = y + 10;
	civ3::engine::window_invalidate(trade, rect);
	char* const made = text();
	civ3::FixedString<0x104>& tip = trade->tip_text;
	tip[0] = 0;
	tip.assign(cstr::view(made));
	civ3::engine::window_show_tip(static_cast<civ3::Window*>(self), tip.ptr(), rect);
	kept = row;
}

// The city cursor, where the preferences' 0x80000 has it, once; the call
// goes below the caller's frame.
void city_cursor(TradeAdvisor* self) {
	if (!(the_game().preferences & 0x80000) || self->cursor_set) return;
	civ3::engine::window_set_cursor_image(static_cast<civ3::Window*>(self), &the_city_cursor(), city_cursor_x(), city_cursor_y());
	self->cursor_set = 1;
}

// The pointer's sound over an item.
void pointer_sound() {
	if (engine::feedback_on()) engine::feedback_play(::civ3::source_literals::str_mouseoverright.ptr());
}

// A block of the heap of a flag per good, cleared.
uint8_t* good_flags() {
	const uint32_t goods = static_cast<uint32_t>(the_scenario().resource_count);
	if (!goods) return nullptr;
	uint8_t* const block = static_cast<uint8_t*>(civ3::crt::operator_new(goods));
	std::memset(raw_bytes(block), 0, goods);
	return block;
}

} // namespace
} // namespace civ3::ui

bool civ3::TradeAdvisor::explain_received(int32_t x, int32_t y, bool pressed) {
	TradeAdvisor* self = this;
	civ3::FixedString<0x100> text_storage{};
	uint8_t* const used = ui::good_flags();
	const auto done = [&](bool said) {
		civ3::crt::operator_delete(used);
		return said;
	};
	Player* p = ui::me();
	City* capital = ui::city_at(p->capital);
	const int32_t left = self->received_box.left;
	int32_t row = left + 0x46, total = 0;
	for (int32_t g = 0; g < the_scenario().resource_count; ++g) {
		if (!ui::me()->uses_received_resource(g)) continue;
		raw_bytes(used)[g] = 1;
		total += 1 + ui::me()->spare_resources[g];
	}
	const int32_t step = ui::icon_step(total, self->received_box.right - left, 0x46);
	Map* map = &the_map();
	// The distance of the city nearest the tile, kept from one tile to
	// the next until a row passes.
	int32_t nearest = 0x5f5e0ff;
	for (int32_t g = 0; g < the_scenario().resource_count; ++g) {
		if (!raw_bytes(used)[g]) continue;
		int32_t offers = ui::me()->count_resource_offers(g);
		// The player's tiles of the good on the trade network: each past
		// those it offers away is a row of the city nearest it.
		for (uint32_t i = 0; i < map->tile_count; ++i) {
			Tile* t = map->tile(static_cast<int32_t>(i));
			const uint32_t owner = t->has_colony() ? static_cast<uint32_t>(t->building_owner())
			                                              : static_cast<uint32_t>(t->get_territory()) & 0xff;
			if (!owner || owner != static_cast<uint32_t>(civ3::the_main_screen().screen_player) || t->connected_city[static_cast<int32_t>(owner)] == -1) continue;
			const auto good = t->resource_visible_to(static_cast<int32_t>(owner));
			if (good == -1 || good >= the_scenario().resource_count ||
			    !civ3::the_scenario().resources[good].is_tradable() || good != g)
				continue;
			const auto half = static_cast<int32_t>(map->width >> 1);
			const auto index = static_cast<int32_t>(i & 0xffff);
			const uint32_t ty = static_cast<uint32_t>(index / half) & 0xffff, tx = (static_cast<uint32_t>(index / half & 1) + static_cast<uint32_t>(index % half) * 2) & 0xffff;
			if (!the_trade_net().tile_connected(capital, static_cast<int32_t>(tx), static_cast<int32_t>(ty)))
				continue;
			if (offers) {
				--offers;
				continue;
			}
			City* city = nullptr;
			for (int32_t k = 0; k <= the_city_list().last; ++k) {
				City* at = ui::city_at(k);
				if (!at || !ui::mine(at)) continue;
				const int32_t dx = static_cast<int32_t>(tx) - at->x;
				const int32_t dy = static_cast<int32_t>(ty) - at->y;
				if (dy * dy + dx * dx < nearest) {
					city = at;
					nearest = dy * dy + dx * dx;
				}
			}
			if (city && x > row && x < row + step - 5) {
				if (pressed) {
					ui::open_resource(g);
					return done(true);
				}
				if (self->hover[1] != row) {
					ui::show_tip(self, self->hover[1], row, x, y, [&] {
						// Where the original's frame has it, below which the calls go.
						char* const text = text_storage.ptr();
						civ3::crt::format(text, ::civ3::source_literals::str_two_texts.ptr(), civ3::crt::string_arg(trade_label(self, ui::TradeLabel::received_city_tip).ptr()), civ3::crt::string_arg(city->name.ptr()));
						return text;
					});
					ui::city_cursor(self);
					ui::pointer_sound();
				}
				return done(true);
			}
			row += step;
			nearest = 0x98967f;
		}
	}
	return done(false);
}

bool civ3::TradeAdvisor::explain_spare(int32_t x, int32_t y, bool pressed) {
	TradeAdvisor* self = this;
	civ3::FixedString<0x100> text_storage{};
	uint8_t* const spare = ui::good_flags();
	const auto done = [&](bool said) {
		civ3::crt::operator_delete(spare);
		return said;
	};
	const auto count = [&](int32_t g) {
		return ui::me()->count_resource_spare(g);
	};
	const int32_t left = self->spare_box.left;
	int32_t row = left + 0x46, total = 0;
	for (int32_t g = 0; g < the_scenario().resource_count; ++g) {
		if (!count(g)) continue;
		raw_bytes(spare)[g] = 1;
		total += count(g);
	}
	const int32_t step = ui::icon_step(total, self->spare_box.right - left, 0x46);
	for (int32_t g = 0; g < the_scenario().resource_count; ++g) {
		if (!raw_bytes(spare)[g]) continue;
		// Each copy to spare a row; over one, the first other in the game
		// that buys the good of the player (a deal's item of kind 5 or 6)
		// and not yet passed in the row.
		bool passed[32] = {};
		for (int32_t k = 0; k < count(g); ++k) {
			for (int32_t q = 1; q < 32; ++q) {
				Player* them = player(q);
				if (!(the_game().player_bits & (1u << (static_cast<uint32_t>(them->id) & 31))) || q == civ3::the_main_screen().screen_player) continue;
				if (!them->trades_resource_with(civ3::the_main_screen().screen_player))
					continue;
				for (TripleNode* node = them->lists[the_main_screen().screen_player].head;
				     node; node = node->next) {
					const int32_t kind = node->item[0];
					if ((kind != 5 && kind != 6) || node->item[1] != g) continue;
					if (!passed[q] && x > row && x < row + step - 5) {
						if (pressed) ui::open_resource(g);
						if (self->hover[2] != row) {
							ui::show_tip(self, self->hover[2], row, x, y, [&] {
								// Where the original's frame has it, below which the calls go.
								char* const text = text_storage.ptr();
								char* const good = the_scenario().resources[g].name.ptr();
								char* const name = them->civ_formal_name();
								civ3::crt::format(text, ::source_literals::str_good_and_civ.ptr(), civ3::crt::string_arg(trade_label(self, ui::TradeLabel::resource_and_civ_tip).ptr()), civ3::crt::string_arg(good), civ3::crt::string_arg(name));
								return text;
							});
							ui::pointer_sound();
						}
						ui::city_cursor(self);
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

bool civ3::TradeAdvisor::explain_unused(int32_t x, int32_t y, bool pressed) {
	TradeAdvisor* self = this;
	civ3::FixedString<0x100> text_storage{};
	uint8_t* const offered = ui::good_flags();
	const auto done = [&](bool said) {
		civ3::crt::operator_delete(offered);
		return said;
	};
	const auto count = [&](int32_t g) {
		return ui::me()->count_resource_offers(g);
	};
	const int32_t left = self->unused_box.left;
	int32_t row = left + 0x46, total = 0;
	for (int32_t g = 0; g < the_scenario().resource_count; ++g) {
		if (!count(g)) continue;
		raw_bytes(offered)[g] = 1;
		total += count(g);
	}
	const int32_t step = ui::icon_step(total, self->unused_box.right - left, 0x46);
	for (int32_t g = 0; g < the_scenario().resource_count; ++g) {
		if (!raw_bytes(offered)[g]) continue;
		// Each offer a row; over one, the first other in the game that the
		// player sells the good to (its deal's item of kind 5 or 6) not yet
		// passed, where as many as the row's number are passed in turn.
		bool passed[32] = {};
		for (int32_t k = 0; k < count(g);) {
			int32_t left_to_pass = ++k;
			for (int32_t q = 1; q < 32; ++q) {
				Player* them = player(q);
				if (!(the_game().player_bits & (1u << (static_cast<uint32_t>(them->id) & 31))) || q == civ3::the_main_screen().screen_player) continue;
				if (!ui::me()->trades_resource_with(q)) continue;
				for (TripleNode* node = ui::me()->lists[q].head; node; node = node->next) {
					const int32_t kind = node->item[0];
					if ((kind != 5 && kind != 6) || node->item[1] != g) continue;
					if (!passed[q] && x > row && x < row + step - 5) {
						if (pressed) ui::open_resource(g);
						if (self->hover[3] != row) {
							ui::show_tip(self, self->hover[3], row, x, y, [&] {
								// Where the original's frame has it, below which the calls go.
								char* const text = text_storage.ptr();
								char* const good = the_scenario().resources[g].name.ptr();
								char* const name = them->civ_formal_name();
								civ3::crt::format(text, ::source_literals::str_three_texts.ptr(), civ3::crt::string_arg(good), civ3::crt::string_arg(trade_label(self, ui::TradeLabel::location_separator).ptr()), civ3::crt::string_arg(name));
								return text;
							});
							ui::pointer_sound();
						}
						ui::city_cursor(self);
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

bool civ3::TradeAdvisor::explain_city(int32_t x, int32_t y, bool pressed) {
	TradeAdvisor* self = this;
	// The rows of the player's cities off the network, past those scrolled
	// by, 0x2c apart: a row's top and its line's bottom.
	int32_t skip = self->offset_unconnected;
	UiRect* first_box = &self->city_boxes[0];
	int32_t top = first_box->top + 5, bottom = first_box->top + 0x25;
	for (int32_t k = 0; k <= the_city_list().last; ++k) {
		City* city = ui::city_at(k);
		if (!city || !ui::mine(city) || ui::reaches(city)) continue;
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
		Map* map = &the_map();
		const auto tile_of = [&](City* at) {
			const uint32_t tx = static_cast<uint16_t>(at->x), ty = static_cast<uint16_t>(at->y);
			return map->tile(static_cast<int32_t>((static_cast<uint32_t>(map->width >> 1) * ty + (tx >> 1)) & 0xffff));
		};
		Tile* capital = tile_of(ui::city_at(ui::me()->capital)), *here = tile_of(city);
		const auto landmass = [&](Tile* t) { return static_cast<int16_t>(t->get_landmass()); };
		const int16_t its = landmass(here);
		const bool shared = landmass(capital) == its;
		if (pressed) {
			civ3::engine::tooltip_hide();
			the_civilopedia().open_entry(::civ3::source_literals::str_gcon_trade.ptr(), 1);
			return true;
		}
		// Where the original's frame has it, below which the calls go.
		civ3::FixedString<0x100> text_storage{};
		char* const text = text_storage.ptr();
		civ3::crt::format(text, ::civ3::source_literals::str_four_texts.ptr(), civ3::crt::string_arg(trade_label(self, ui::TradeLabel::no_route_tip).ptr()), civ3::crt::string_arg(trade_label(self, shared ? ui::TradeLabel::same_landmass : ui::TradeLabel::different_landmass).ptr()), civ3::crt::string_arg(trade_label(self, ui::TradeLabel::location_separator).ptr()), civ3::crt::string_arg(city->name.ptr()));
		if (self->hover[4] != top) {
			ui::show_tip(self, self->hover[4], top, x, y, [&] { return text; });
			ui::pointer_sound();
		}
		ui::city_cursor(self);
		return true;
	}
	return false;
}

bool civ3::TradeAdvisor::explain_civ(int32_t x, int32_t y, bool pressed) {
	TradeAdvisor* self = this;
	// The tips' text, where the original's frame has it; the calls go below
	// its frame.
	civ3::FixedString<0x100> text_storage{};
	char* const text = text_storage.ptr();
	City* capital = ui::city_at(ui::me()->capital);
	// The box under the pointer of the eight, or -1, and who it shows (from
	// the list's first, or past those scrolled by).
	const auto box_at = [&]() -> int32_t {
		for (int32_t k = 0; k < 8; ++k) {
			if (ui::inside(&self->civ_boxes[k], x, y)) return k;
		}
		return -1;
	};
	const auto civ = [&](int32_t k) -> decltype(auto) { return self->civ_ids[k]; };
	const int32_t k = box_at();
	const int32_t over = k == -1 ? -1 : civ(k);
	if (over != self->hover[0]) {
		self->hover[0] = over;
		if (over != -1 && engine::feedback_on()) engine::feedback_play(::civ3::source_literals::str_mouseoverdoubleclick.ptr());
	}
	if (k != -1 && over > 0 && !ui::routed(over)) {
		// Why there is no route: a war, an embargo either way, or the two
		// capitals' landmasses.
		Player* them = player(over);
		City* theirs = ui::city_at(them->capital);
		if (!theirs) return true;
		const auto noun = [&] { return them->civ_noun(); };
		const auto arrow = [&] {
			civ3::engine::window_set_cursor(static_cast<civ3::Window*>(self), 0x7f00);
			self->cursor_set = 0;
		};
		if (ui::me()->at_war[over]) {
			civ3::crt::format(text, ::source_literals::str_two_texts_exclaimed.ptr(), civ3::crt::string_arg(trade_label(self, ui::TradeLabel::war_tip).ptr()), civ3::crt::string_arg(noun()));
			arrow();
		} else if (ui::me()->embargoes[over]) {
			civ3::crt::format(text, ::civ3::source_literals::str_two_texts.ptr(), civ3::crt::string_arg(trade_label(self, ui::TradeLabel::our_embargo_tip).ptr()), civ3::crt::string_arg(noun()));
			arrow();
		} else if (them->embargoes[civ3::the_main_screen().screen_player]) {
			civ3::crt::format(text, ::civ3::source_literals::str_two_texts.ptr(), civ3::crt::string_arg(noun()), civ3::crt::string_arg(trade_label(self, ui::TradeLabel::their_embargo_tip).ptr()));
			arrow();
		} else {
			Map* map = &the_map();
			const auto tile_of = [&](City* at) {
				const uint32_t tx = static_cast<uint16_t>(at->x), ty = static_cast<uint16_t>(at->y);
				return map->tile(static_cast<int32_t>((static_cast<uint32_t>(map->width >> 1) * ty + (tx >> 1)) & 0xffff));
			};
			Tile* ours = tile_of(capital), *there = tile_of(theirs);
			const auto landmass = [&](Tile* t) { return static_cast<int16_t>(t->get_landmass()); };
			const int16_t our_landmass = landmass(ours);
			const bool shared = our_landmass == landmass(there);
			if (pressed) {
				civ3::engine::tooltip_hide();
				the_civilopedia().open_entry(::civ3::source_literals::str_gcon_trade.ptr(), 1);
				return true;
			}
			civ3::crt::format(text, ::civ3::source_literals::str_four_texts.ptr(), civ3::crt::string_arg(trade_label(self, ui::TradeLabel::no_route_tip).ptr()), civ3::crt::string_arg(trade_label(self, shared ? ui::TradeLabel::same_landmass : ui::TradeLabel::different_landmass).ptr()), civ3::crt::string_arg(trade_label(self, ui::TradeLabel::location_separator).ptr()), civ3::crt::string_arg(theirs->name.ptr()));
			ui::city_cursor(self);
		}
		if (self->hover[6] == over || pressed) return true;
		ui::show_tip(self, self->hover[6], over, x, y, [&] { return text; });
		return true;
	}
	// One with a route: the goods it can sell the player, an icon's step
	// along.
	if (k == -1) return false;
	const int32_t other = civ(k + self->offset_civs);
	if (other == -1 || !ui::routed(other)) return false;
	Player* them = player(other);
	const auto sells = [&](int32_t g) {
		return static_cast<uint8_t>(them->can_export(civ3::the_main_screen().screen_player, g, true, 1, true)) != 0;
	};
	UiRect* first_box = &self->civ_boxes[0];
	const int32_t left = first_box->left;
	int32_t total = 0;
	for (int32_t g = 0; g < the_scenario().resource_count; ++g) total += sells(g);
	const int32_t step = ui::icon_step(total, first_box->right - left, 0x5a);
	int32_t row = left + 0x5a;
	for (int32_t g = 0; g < the_scenario().resource_count; ++g) {
		if (!sells(g)) continue;
		if (x > row && x < row + step && self->hover[5] != row) {
			if (pressed) {
				ui::open_resource(g);
				return true;
			}
			char* const good = the_scenario().resources[g].name.ptr();
			char* const name = them->civ_formal_name();
			civ3::crt::format(text, ::source_literals::str_good_and_civ.ptr(), civ3::crt::string_arg(trade_label(self, ui::TradeLabel::resource_and_civ_tip).ptr()), civ3::crt::string_arg(good), civ3::crt::string_arg(name));
			ui::show_tip(self, self->hover[5], row, x, y, [&] { return text; });
			ui::city_cursor(self);
		}
		row += step;
	}
	return true;
}

void civ3::TradeAdvisor::click(int32_t x, int32_t y) {
	word_box_click(x, y);
	ui::explain(this, x, y, 0);
}

void civ3::TradeAdvisor::right_click(int32_t x, int32_t y) { ui::explain(this, x, y, 1); }

namespace civ3::ui {
namespace {

// `count` icons from x, squeezed to the box, each drawn by `draw` once
// shadowed and once over the shadows.
int32_t sum_goods(auto&& of) {
	int32_t total = 0;
	for (int32_t g = 0; g < the_scenario().resource_count; ++g) total += of(static_cast<uint32_t>(g));
	return total;
}

} // namespace
} // namespace civ3::ui

void civ3::TradeAdvisor::draw_received() {
	TradeAdvisor* self = this;
	const int32_t left = self->received_box.left;
	ui::append_guest(civ3::temp_str(), trade_label(self, ui::TradeLabel::received).ptr());
	ui::draw_temp(self, left + 0xf, self->received_box.top + 0x1d);
	ui::clear_temp();
	const int32_t top = self->received_box.top + 10;
	const auto used = [&](uint32_t g) { return static_cast<uint8_t>(ui::me()->uses_received_resource(static_cast<int32_t>(g))) != 0; };
	const auto extra = [&](uint32_t g) { return static_cast<int32_t>(ui::me()->spare_resources[static_cast<int32_t>(g)]); };
	const int32_t total = ui::sum_goods([&](uint32_t g) { return used(g) ? 1 + extra(g) : 0; });
	const int32_t step = ui::icon_step(total, self->received_box.right - left, 0x46);
	int32_t x = left + 0x37;
	ui::sum_goods([&](uint32_t g) {
		if (used(g))
			for (int32_t k = 0; k < extra(g) + 1; ++k, x += step) ui::draw_shadow(self, g, x, top);
		return 0;
	});
	x = left + 0x37;
	ui::sum_goods([&](uint32_t g) {
		if (used(g))
			for (int32_t k = 0; k < extra(g) + 1; ++k, x += step) {
				ui::draw_icon(self, g, x, top);
				ui::draw_shadow(self, g, x, top);
			}
		return 0;
	});
}

namespace civ3::ui {
namespace {

// The spare and the unused goods' lists: the label, then a count of each,
// the second pass from the first box's left, as the original has it.
template <auto Counter>
void draw_counted(TradeAdvisor* self, UiRect* box, TradeLabel text, int32_t label_y) {
	const int32_t left = box->left, up = box->top;
	append_guest(civ3::temp_str(), trade_label(self, text).ptr());
	draw_temp(self, left + 0xf, up + label_y);
	clear_temp();
	const int32_t top = up + 5;
	const auto count = [&](uint32_t g) { return (me()->*Counter)(static_cast<int32_t>(g)); };
	const int32_t total = sum_goods(count);
	const int32_t step = icon_step(total, box->right - left, 0x46);
	int32_t x = left + 0x37;
	sum_goods([&](uint32_t g) {
		for (int32_t k = count(g); k > 0; --k, x += step) draw_shadow(self, g, x, top);
		return 0;
	});
	x = self->received_box.left + 0x37;
	sum_goods([&](uint32_t g) {
		for (int32_t k = count(g); k > 0; --k, x += step) draw_icon(self, g, x, top);
		return 0;
	});
}

} // namespace
} // namespace civ3::ui

void civ3::TradeAdvisor::draw_spare() { ui::draw_counted<&civ3::Player::count_resource_spare>(this, &spare_box, ui::TradeLabel::spare, 0x19); }

void civ3::TradeAdvisor::draw_unused() { ui::draw_counted<&civ3::Player::count_resource_offers>(this, &unused_box, ui::TradeLabel::unused, 0x14); }

void civ3::TradeAdvisor::draw_city_goods(UiRect* box, City* city) {
	TradeAdvisor* self = this;
	if (!city) return;
	const auto has = [&](uint32_t g) { return static_cast<uint8_t>(city->has_resource(static_cast<int32_t>(g))) != 0; };
	const int32_t left = box->left, top = box->top - 4;
	const int32_t total = ui::sum_goods([&](uint32_t g) { return has(g) ? 1 : 0; });
	const int32_t step = ui::icon_step(total, box->right - left, 0x5a);
	int32_t x = left + 0x5a;
	ui::sum_goods([&](uint32_t g) {
		if (has(g)) {
			ui::draw_shadow(self, g, x, top);
			x += step;
		}
		return 0;
	});
	x = left + 0x5a;
	ui::sum_goods([&](uint32_t g) {
		if (has(g)) {
			ui::draw_icon(self, g, x, top);
			x += step;
		}
		return 0;
	});
}

void civ3::TradeAdvisor::draw_civ(UiRect* box, int32_t other) {
	TradeAdvisor* self = this;
	Player* them = player(other);
	DrawingFont* font = civ3::ui::font_get(0xc, 0);
	civ3::engine::surface_set_style0(self, 0x80000000, ~0u, 2, 2);
	ui::clear_temp();
	ui::append_guest(civ3::temp_str(), them->civ_formal_name());
	ui::fit(self, 0x50);
	const int32_t left = box->left, up = box->top;
	civ3::engine::surface_draw_text_at(self, font, civ3::temp_str().ptr(), static_cast<uint32_t>(left + 10), static_cast<uint32_t>(up + 0x11), static_cast<int32_t>(civ3::temp_str().size()));
	ui::clear_temp();
	const auto sells = [&](uint32_t g) {
		return static_cast<uint8_t>(them->can_export(civ3::the_main_screen().screen_player, static_cast<int32_t>(g), true, 1, true)) != 0;
	};
	const int32_t total = ui::sum_goods([&](uint32_t g) { return sells(g) ? 1 : 0; });
	const int32_t step = ui::icon_step(total, box->right - left, 0x5a);
	int32_t x = left + 0x5a;
	ui::sum_goods([&](uint32_t g) {
		if (sells(g)) {
			ui::draw_shadow(self, g, x, up - 7);
			x += step;
		}
		return 0;
	});
	x = left + 0x5a;
	ui::sum_goods([&](uint32_t g) {
		if (sells(g)) {
			ui::draw_icon(self, g, x, up - 7);
			x += step;
		}
		return 0;
	});
}

void civ3::TradeAdvisor::move(int32_t x, int32_t y) {
	TradeAdvisor* self = this;
	static_cast<civ3::Advisor*>(self)->word_box_move(x, y);
	const bool said = ui::explain(self, x, y, 0);
	if (!said)
		for (uint32_t k = 0; k < 7; ++k) self->hover[k] = -1;
	const bool taken = static_cast<uint8_t>(the_advisors().hover_tabs(x, y)) != 0;
	if (taken || said) return;
	civ3::engine::tooltip_hide();
	if (!self->cursor_set) return;
	civ3::engine::window_set_cursor(static_cast<civ3::Window*>(self), 0x7f00);
	self->cursor_set = 0;
}

void civ3::TradeAdvisor::scrolled(int32_t which, int32_t position) {
	TradeAdvisor* self = this;
	TradeAdvisor* screen = self;
	switch (which) {
	case 0: screen->offset_civs = position; break;
	case 1: screen->offset_unconnected = position; break;
	case 2: screen->offset_connected = position; break;
	}
	static_cast<::civ3::Window*>(self)->refresh();
}

void civ3::TradeAdvisor::double_click(int32_t x, int32_t y) {
	TradeAdvisor* self = this;
	const auto over = [&](uint32_t k) { return ui::inside(&self->civ_boxes[static_cast<int32_t>(k)], x, y); };
	const auto first = [&]() -> int32_t {
		for (uint32_t k = 0; k < 8; ++k)
			if (over(k)) return self->civ_ids[k];
		return -1;
	};
	for (uint32_t k = 0; k < 8; ++k) {
		if (!over(k)) continue;
		if (first() == -1 || diplomacy_form_is_open()) continue;
		self->busy = 1;
		static_cast<::civ3::Window*>(static_cast<Window*>(self)->parent)->close();
		the_diplomacy_form().do_diplomacy(-1, 0, first(), uint8_t{1}, uint8_t{0}, uint8_t{0}, nullptr, nullptr);
		self->busy = 0;
	}
}

void civ3::TradeAdvisor::wheel(int32_t delta, int32_t x, int32_t y) {
	TradeAdvisor* self = this;
	civ3::engine::tooltip_hide();
	const int32_t d = delta > 0 ? -1 : delta < 0 ? 1 : 0;
	if (y > 0x299 || y < 0x157) return;
	if (x >= 0 && x <= 0xf4) {
		const int32_t count = ui::count_cities(true), to = self->offset_connected + d;
		if (to < 0 || to > count - 0x13) return;
		self->offset_connected = to;
		static_cast<Window*>(self)->refresh();
	} else if (x >= 0x100 && x <= 0x216) {
		// The count is of the cities on the network here too, and the limit
		// tests where the list was.
		const int32_t count = ui::count_cities(true), now = self->offset_unconnected;
		if (now + d < 0 || now > count - 7) return;
		self->offset_unconnected = now + d;
		static_cast<Window*>(self)->refresh();
	} else if (x >= 0x22c && x <= 0x3c0) {
		if (self->offset_civs + d < 0) return;
		const auto routes = [&] { return static_cast<int32_t>(self->count_routed()); };
		const auto none = [&] { return static_cast<int32_t>(self->count_no_route()); };
		const int32_t a = routes() < 1 ? routes() : 1;
		const int32_t b = none() < 1 ? none() : 1;
		const int32_t partners = ui::count_trades();
		const int32_t to = self->offset_civs + d;
		const int32_t n = none();
		const int32_t r = routes();
		if (to > b + a + n + partners + r - 7) return;
		self->offset_civs = to;
		static_cast<Window*>(self)->refresh();
	}
}

uint32_t civ3::TradeAdvisor::frame_extent() { return busy; }

namespace civ3::ui {

// The advisors' base, a button (0x22e8), its regions' table (0x2b2c) and
// three scroll bars, and its vtables; the six dwords at 0x22c8 none.
TradeAdvisor* trade_construct(TradeAdvisor* self) {
	construct_advisor_base(static_cast<Advisor*>(self));
	construct_button(&self->close);
	construct_table(&self->regions);
	for (ScrollBar* bar : {&self->scroll_connected, &self->scroll_civs, &self->scroll_cities}) construct_scroll_bar(bar);
	for (uint32_t k = 1; k < 7; ++k) self->hover[k] = -1;
	new (static_cast<civ3::Form*>(self)) civ3::TradeAdvisor;
	return self;
}

} // namespace civ3::ui

void civ3::TradeAdvisor::destruct() {
	Form* self = this;
	new (self) civ3::TradeAdvisor;
	TradeAdvisor* trade = static_cast<TradeAdvisor*>(self);
	for (ScrollBar* bar : {&trade->scroll_cities, &trade->scroll_civs, &trade->scroll_connected}) ui::destruct_scroll_bar(bar);
	ui::destruct_table(&trade->regions);
	ui::button_destruct(&trade->close);
	ui::destruct_advisor_base(static_cast<Advisor*>(self));
}

// The trade advisor's words' parameters (trade_advisor_advice): each counts
// what it speaks of, and of those names the one that rand picks (among the
// count's low 16 bits). Their `this` is the trade advisor, which they do
// not read.
namespace civ3::ui {
namespace {
Player* screen_player_of() { return player(static_cast<uint32_t>(civ3::the_main_screen().screen_player)); }
uint32_t pick(uint32_t count) {
	const uint32_t n = count & 0xffff;
	return n ? static_cast<uint32_t>(static_cast<int32_t>(civ3::crt::rand()) % static_cast<int32_t>(n)) & 0xffff : 0;
}
void param_text(uint32_t index, char* text) { civ3::engine::text_param_string(index, text, -1, -1); }
// Whether a player is in the game and played by a person.
bool human_in_game(int32_t p, bool in_game_first) {
	Game* game = &the_game();
	const uint32_t bit = 1u << (static_cast<uint32_t>(player(static_cast<uint32_t>(p))->id) & 31);
	return in_game_first ? (game->player_bits & bit) && (game->human_players & bit)
	                     : (game->human_players & bit) && (game->player_bits & bit);
}
} // namespace
} // namespace civ3::ui

// TRADEADVICEMORE's good (0x005af690): one the screen player has
// (players::imports_resource) and none of to spare. Whether there is one.
bool civ3::TradeAdvisor::more_advice() {
	const int32_t goods = static_cast<int32_t>(static_cast<uint32_t>(civ3::the_scenario().resource_count));
	const auto wanted = [&](int32_t g) {
		Player* me = ui::screen_player_of();
		return me->imports_resource(g) && !me->spare_resources[g];
	};
	uint32_t count = 0;
	for (int32_t g = 0; g < goods; ++g)
		if (wanted(g)) ++count;
	if (!count) return false;
	uint32_t k = ui::pick(count);
	for (int32_t g = 0; g < goods; ++g) {
		if (!wanted(g)) continue;
		if (!k) {
			ui::param_text(0, the_scenario().resources[g].name.ptr());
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
bool civ3::TradeAdvisor::route_advice() {
	const auto candidate = [&](int32_t j) {
		Game* game = &the_game();
		const uint32_t bit = 1u << (static_cast<uint32_t>(player(static_cast<uint32_t>(j))->id) & 31);
		const int32_t me = civ3::the_main_screen().screen_player;
		if (!(game->human_players & bit) || j == me || !(game->player_bits & bit)) return false;
		if (!(player(static_cast<uint32_t>(me))->contact[j] & Player::has_contact)) return false;
		return !player(static_cast<uint32_t>(me))->trade_route_to(j, true);
	};
	uint32_t count = 0;
	for (int32_t j = 0; j < 32; ++j)
		if (candidate(j)) ++count;
	if (!count) return false;
	uint32_t k = ui::pick(count);
	for (int32_t j = 1; j < 32; ++j) {
		if (!candidate(j)) continue;
		if (!k) {
			ui::param_text(0, player(static_cast<uint32_t>(j))->civ_noun());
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
bool civ3::TradeAdvisor::embargo_advice() {
	const auto me = [&] { return civ3::the_main_screen().screen_player; };
	const auto enemy = [&](int32_t i) {
		return i != me() && ui::human_in_game(i, true) && player(static_cast<uint32_t>(me()))->at_war[i];
	};
	const auto partner = [&](int32_t i, int32_t j) {
		return i != j && j != me() && ui::human_in_game(j, false) &&
		       player(static_cast<uint32_t>(me()))->can_sign_embargo(i, j, false);
	};
	uint32_t count = 0;
	for (int32_t i = 0; i < 32; ++i)
		if (enemy(i))
			for (int32_t j = 0; j < 32; ++j)
				if (partner(i, j)) ++count;
	if (!count) return false;
	uint32_t k = ui::pick(count);
	for (int32_t i = 0; i < 32; ++i) {
		if (!enemy(i)) continue;
		for (int32_t j = 0; j < 32; ++j) {
			if (!partner(i, j)) continue;
			if (!k) {
				ui::param_text(0, player(static_cast<uint32_t>(j))->civ_noun());
				ui::param_text(1, player(static_cast<uint32_t>(i))->civ_formal_name());
				return true;
			}
			--k;
		}
	}
	return true;
}

// TRADEADVICEWEHAVENOTHING's condition (0x005afb80): the screen player has
// none of the goods.
bool civ3::TradeAdvisor::has_nothing() {
	const int32_t goods = static_cast<int32_t>(static_cast<uint32_t>(civ3::the_scenario().resource_count));
	bool none = true;
	for (int32_t g = 0; g < goods; ++g)
		if (ui::screen_player_of()->imports_resource(g)) none = false;
	return none;
}

// The copies of a good `player` has to spare for `other` (0x005afcd0): its
// spare count, where it has the good and may export it to the other.
uint32_t civ3::TradeAdvisor::net_resource_amount(int32_t good, int32_t from, int32_t to) {
	Player* p = player(static_cast<uint32_t>(from));
	if (!p->imports_resource(good)) return 0;
	if (!p->can_export(to, good, true, 1, true)) return 0;
	return p->spare_resources[good];
}

void civ3::TradeAdvisor::delete_instance(uint32_t a0) {
	Form* self = this;
	uint32_t flags = a0;
	destruct();
	if (flags & 1) civ3::crt::operator_delete(self);
}

void civ3::TradeAdvisor::delete_owned(uint32_t a0) {
	Surface* surface = static_cast<civ3::Surface*>(this);
	static_cast<TradeAdvisor*>(Form::from_surface(surface))->TradeAdvisor::delete_instance(a0);
}
