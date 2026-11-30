// The demographics screen (civ3/include/civ3/ui/advisor_demographics.h).
//
// The statistics' floats are the original's x87 at Windows' 53 bits: a double
// reckoned and stored as a float, each comparison with the double unrounded.

#include "civ3/engine/window_graphics.h"
#include "civ3/engine/state.h"
#include "civ3/ui/ui_styles.h"
#include "civ3/ui/city_draw.h"
#include "civ3/engine/text.h"
#include "civ3/ui/popup.h"
#include "civ3/engine/drawing.h"
#include "civ3/image_strings.h"
#include "civ3/engine/files.h"
#include "civ3/engine/window.h"
#include "civ3/game/audio.h"
#include "civ3/engine/sprites.h"
#include "civ3/ui/controls.h"
#include "civ3/net/multiplayer.h"
#include "civ3/game/labels.h"
#include "civ3/ui/main_screen.h"
#include "civ3/guest/override.h"
#include "civ3/ui/context_menu.h"

namespace {
namespace source_literals {

CIV3_STRING(str_art_demographics, "art\\advisors\\demographics.pcx");
CIV3_STRING(str_demo_win, "DEMO_WIN");

} // namespace source_literals
} // namespace

#include "platform/timer.h"
#include "platform/window.h"
#include "platform/cp1252.h"
#include "civ3/ui/advisor_demographics.h"
#include "civ3/ui/front_end.h"
#include "civ3/guest/global.h"
#include "civ3/text.h"

#include <algorithm>
#include <array>
#include <cstring>

#include "civ3/crt/runtime.h"
#include "civ3/crt/strings.h"
#include "civ3/game/biq/building.h"
#include "civ3/game/city.h"
#include "civ3/game/game.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/game/scenario.h"
#include "civ3/game/paths.h"
#include "civ3/ui/screen_lifetimes.h"
#include "civ3/ui/civilopedia.h"
#include "civ3/ui/state.h"
#include "civ3/game/state.h"

namespace civ3::ui {

namespace {

using D = Demographics;
using PerPlayerF = std::array<float, 32>;
using PerPlayerI = std::array<int32_t, 32>;

constexpr uint32_t label_exit = 0x6f0;  // "Exit"
// A jgl surface's fill of a rectangle at an alpha.

// Each city of the game, in the list's order.
template <class Fn> void each_city(Fn fn) {
	IdList* cities = &the_city_list();
	for (int32_t id = 0; id <= cities->last; ++id)
		if (City* city = static_cast<City*>(cities->object(id))) fn(city);
}

// The others ranked with the screen's player: in the game, past the
// barbarians.
bool ranked(int32_t p) {
	const uint32_t id = static_cast<uint32_t>(player(p)->id);
	return (the_game().player_bits & (1u << (id & 31))) && p != civ3::screen_player() && id != 0;
}

// The rank: one more for each other for whom `better(p)` holds.
template <class Fn> int32_t rank_where(Fn better) {
	int32_t rank = 1;
	for (int32_t p = 0; p < 32; ++p)
		if (ranked(p) && better(p)) ++rank;
	return rank;
}

// Each tile that a player holds, with that player. Its territory is asked
// anew for each use, as the original asks it.
template <class Fn> void each_held_tile(Fn fn) {
	Map* map = &the_map();
	for (int32_t i = 0; i < map->tile_count; ++i) {
		const auto tile = [&] { return map->tile(i); };
		if (tile()->get_territory()) fn(tile);
	}
}

// Plain double compares: false for NaN, matching the original's fcom checks.
double at_most_99(float v) { return v < 99.0 ? static_cast<double>(v) : 99.0; }

// A building's part in literacy and life expectancy.
constexpr double a_third = 0x1.5555555555555p-2;

} // namespace
} // namespace civ3::ui

double civ3::Demographics::approval(int32_t* rank) {
	ui::PerPlayerF rate{};
	ui::PerPlayerI citizens{};
	ui::each_city([&](City* city) {
		const int32_t size = city->population.size;
		citizens[city->owner] += size;
		const int32_t idle = city->citizens_in_mood(2);
		const int32_t content = city->citizens_in_mood(0);
		float& r = rate[city->owner];
		r = static_cast<float>(static_cast<double>(size - idle + content) + r);
	});
	const int32_t mine = civ3::screen_player();
	const float own = static_cast<float>(static_cast<double>(rate[mine]) * 50.0 /
	                                     static_cast<double>(std::max(citizens[mine], 1)));
	(*rank) = ui::rank_where([&](int32_t p) {
		return (static_cast<double>(rate[p]) * 50.0 / static_cast<double>(citizens[p]) > own);
	});
	return own;
}

double civ3::Demographics::population(int32_t* rank) {
	ui::PerPlayerF people{};
	ui::each_city([&](City* city) {
		const double size = static_cast<float>(city->population.size);
		const int32_t factor = static_cast<int32_t>(
		    static_cast<uint32_t>(player(city->owner)->food_cost_factor(false)));
		if (!factor) divide_error("demographics_population");
		const int32_t stored = static_cast<int32_t>(static_cast<uint32_t>(city->food) * 10000u) / factor;
		float& v = people[city->owner];
		v = static_cast<float>(static_cast<double>(stored) + (size + 1.0) * size * 0.5 * 10000.0 + v);
	});
	const float own = people[civ3::screen_player()];
	(*rank) = ui::rank_where([&](int32_t p) { return (people[p] > own); });
	return own;
}

double civ3::Demographics::gnp(int32_t* rank) {
	ui::PerPlayerF gnp{};
	for (int32_t p = 0; p < 32; ++p)
		if (the_game().player_bits & (1u << (static_cast<uint32_t>(player(p)->id) & 31)))
			gnp[p] = static_cast<float>(player(p)->gnp());
	const float own = gnp[civ3::screen_player()];
	(*rank) = ui::rank_where([&](int32_t p) { return (gnp[p] > own); });
	return own;
}

double civ3::Demographics::goods(int32_t* rank) {
	ui::PerPlayerF goods{};
	ui::each_city([&](City* city) {
		float& v = goods[city->owner];
		v = static_cast<float>(static_cast<double>(city->yields[City::shields_net]) + v);
	});
	const float own = goods[civ3::screen_player()];
	(*rank) = ui::rank_where([&](int32_t p) { return (goods[p] > own); });
	return own;
}

double civ3::Demographics::land(int32_t* rank) {
	ui::PerPlayerI tiles{};
	ui::each_held_tile([&](auto tile) { ++tiles[static_cast<int32_t>(tile()->get_territory())]; });
	const int32_t own = tiles[civ3::screen_player()];
	(*rank) = ui::rank_where([&](int32_t p) { return tiles[p] > own; });
	return static_cast<double>(static_cast<int32_t>(static_cast<uint32_t>(own) * 100u));
}

double civ3::Demographics::literacy(int32_t* rank) {
	std::array<uint8_t, 32> has_university{}, checked{};
	ui::PerPlayerI people{};
	ui::PerPlayerF literate{};
	ui::each_city([&](City* city) {
		const uint32_t owner = city->owner;
		const int32_t size = city->population.size;
		people[owner] += size;
		const auto buildings = civ3::the_scenario().buildings;
		for (int32_t b = 0; b < civ3::the_scenario().building_count; ++b) {
			biq::Building* rec = &buildings[b];
			if (!(rec->characteristics & 0x20)) continue;
			if (city->has_improvement(b, true) && !city->improvement_obsolete(b)) {
				const double part = rec->characteristics & 4 ? 1.0 : rec->characteristics & 8 ? 0.5 : ui::a_third;
				literate[owner] = static_cast<float>(static_cast<double>(size) * part + literate[owner]);
			}
			if (!checked[owner] && (rec->characteristics & 4) &&
			    player(owner)->has_tech(rec->required_tech)) {
				has_university[owner] = 1;
				checked[owner] = 1;
			}
		}
	});
	for (uint32_t p = 0; p < 32; ++p)
		if (has_university[p])
			literate[p] = static_cast<float>(static_cast<double>(people[p]) * 3.0 * 0.01 + literate[p]);
	const uint32_t mine = static_cast<uint32_t>(civ3::screen_player());
	const float rate = static_cast<float>(literate[mine] / static_cast<double>(std::max(people[mine], 1)));
	const float own = static_cast<float>(static_cast<double>(rate) * 100.0);
	(*rank) = ui::rank_where([&](int32_t p) {
		return literate[p] / static_cast<double>(std::max(people[p], 1)) * 100.0 > own;
	});
	return ui::at_most_99(own);
}

double civ3::Demographics::disease(int32_t* rank) {
	ui::PerPlayerI tiles{};
	ui::PerPlayerF sick{};
	ui::each_held_tile([&](auto tile) {
		++tiles[static_cast<int32_t>(tile()->get_territory())];
		// The jungle's and the marsh's [guess].
		if (tile()->terrain_type() == 8 || tile()->terrain_type() == 4) {
			float& v = sick[static_cast<int32_t>(tile()->get_territory())];
			v = static_cast<float>(static_cast<double>(v) + 1.0);
		}
	});
	const auto share = [&](uint32_t p) {
		return static_cast<double>(sick[p]) * 100.0 / static_cast<double>(std::max(tiles[p], 1));
	};
	const float own = static_cast<float>(share(static_cast<uint32_t>(civ3::screen_player())));
	(*rank) = ui::rank_where([&](int32_t p) { return (share(static_cast<uint32_t>(p)) < own); });
	return own;
}

double civ3::Demographics::pollution(int32_t* rank) {
	ui::PerPlayerF dirty{};
	ui::each_held_tile([&](auto tile) {
		if (!tile()->has_pollution(0)) return;
		float& v = dirty[static_cast<int32_t>(tile()->get_territory())];
		v = static_cast<float>(static_cast<double>(v) + 1.0);
	});
	const float own = dirty[civ3::screen_player()];
	(*rank) = ui::rank_where([&](int32_t p) { return (dirty[p] < own); });
	return own;
}

double civ3::Demographics::life_expectancy(int32_t* rank) {
	ui::PerPlayerF people{}, helped{};
	ui::each_city([&](City* city) {
		const uint32_t owner = city->owner;
		const auto add = [&](float& v, double part) {
			v = static_cast<float>(static_cast<double>(city->population.size) * part + v);
		};
		add(people[owner], 1.0);
		const auto buildings = civ3::the_scenario().buildings;
		for (int32_t b = 0; b < civ3::the_scenario().building_count; ++b) {
			if (!city->has_improvement(b, true) || city->improvement_obsolete(b))
				continue;
			biq::Building* rec = &buildings[b];
			if (rec->flags & 0x200) add(helped[owner], ui::a_third);
			if (rec->wonder_flags & 0x200) add(helped[owner], 1.0);
			if (rec->flags & 0x800) add(helped[owner], ui::a_third);
			if (rec->flags & 0x1000) add(helped[owner], ui::a_third);
		}
	});
	const auto people_of = [&](uint32_t p) { return (people[p] < 1.0) ? 1.0 : static_cast<double>(people[p]); };
	const uint32_t mine = static_cast<uint32_t>(civ3::screen_player());
	const float own = static_cast<float>(helped[mine] / people_of(mine) * 80.0 + 20.0);
	(*rank) = ui::rank_where([&](int32_t p) {
		return (80.0 / people_of(static_cast<uint32_t>(p)) * helped[p] + 20.0 > own);
	});
	return ui::at_most_99(own);
}

double civ3::Demographics::family_size(int32_t* rank) {
	ui::PerPlayerF children{};
	ui::PerPlayerI cities{};
	ui::each_city([&](City* city) {
		++cities[city->owner];
		const double half = static_cast<double>(city->yields[City::food_surplus]) * 0.5;
		float& v = children[city->owner];
		v = static_cast<float>(v + ((half > 1.0) ? half : 1.0));
	});
	const auto mean = [&](uint32_t p) { return static_cast<double>(children[p]) / static_cast<double>(cities[p]); };
	const float own = static_cast<float>(mean(static_cast<uint32_t>(civ3::screen_player())));
	(*rank) = ui::rank_where([&](int32_t p) { return (mean(static_cast<uint32_t>(p)) > own); });
	return own;
}

double civ3::Demographics::military(int32_t* rank) {
	ui::PerPlayerF units{};
	ui::PerPlayerI people{};
	for (int32_t p = 0; p < 32; ++p)
		if (the_game().player_bits & (1u << (static_cast<uint32_t>(player(p)->id) & 31)))
			units[p] = static_cast<float>(player(p)->military_unit_count);
	ui::each_city([&](City* city) { people[city->owner] += city->population.size; });
	const auto per_person = [&](uint32_t p) {
		return static_cast<double>(units[p]) * 10.0 / static_cast<double>(std::max(people[p], 1));
	};
	const float own = static_cast<float>(per_person(static_cast<uint32_t>(civ3::screen_player())));
	(*rank) = ui::rank_where([&](int32_t p) { return (per_person(static_cast<uint32_t>(p)) > own); });
	return own;
}

double civ3::Demographics::income(int32_t* rank) {
	ui::PerPlayerF income{};
	ui::PerPlayerI people{};
	ui::each_city([&](City* city) {
		const uint32_t owner = city->owner;
		const int32_t size = city->population.size;
		const int32_t goods = civ3::the_scenario().resource_count;
		if (goods > 0) {
			double sum = income[owner];
			for (int32_t g = 0; g < goods; ++g)
				if (city->resources & (1u << (g & 31))) sum += static_cast<double>(size);
			income[owner] = static_cast<float>(sum);
		}
		income[owner] = static_cast<float>(static_cast<double>(size) + income[owner]);
		people[owner] += size;
	});
	const auto per_person = [&](uint32_t p) { return static_cast<double>(income[p]) / static_cast<double>(people[p]); };
	const float own = static_cast<float>(per_person(static_cast<uint32_t>(civ3::screen_player())));
	(*rank) = ui::rank_where([&](int32_t p) { return (per_person(static_cast<uint32_t>(p)) > own); });
	return own;
}

double civ3::Demographics::productivity(int32_t* rank) {
	ui::PerPlayerI output{};
	ui::each_city([&](City* city) {
		output[city->owner] += city->yields[City::commerce_net] + city->yields[City::shields_net] +
		                        city->yields[City::food_surplus];
	});
	const int32_t own = output[civ3::screen_player()];
	(*rank) = ui::rank_where([&](int32_t p) { return output[p] > own; });
	return static_cast<double>(own);
}

void civ3::Demographics::reckon() {
	Demographics* self = this;
	const auto reckon = [&](uint32_t k, auto statistic) {
		int32_t* const rank = &self->ranks[static_cast<int32_t>(k)];
		self->values[static_cast<int32_t>(k)] = static_cast<float>(statistic(rank));
	};
	reckon(0, [&](int32_t* r) { return self->approval(static_cast<int32_t*>(r)); });
	reckon(1, [&](int32_t* r) { return self->population(static_cast<int32_t*>(r)); });
	reckon(2, [&](int32_t* r) { return self->gnp(static_cast<int32_t*>(r)); });
	reckon(3, [&](int32_t* r) { return self->goods(static_cast<int32_t*>(r)); });
	reckon(4, [&](int32_t* r) { return self->land(static_cast<int32_t*>(r)); });
	reckon(5, [&](int32_t* r) { return self->literacy(static_cast<int32_t*>(r)); });
	reckon(6, [&](int32_t* r) { return self->disease(static_cast<int32_t*>(r)); });
	reckon(7, [&](int32_t* r) { return self->pollution(static_cast<int32_t*>(r)); });
	reckon(8, [&](int32_t* r) { return self->life_expectancy(static_cast<int32_t*>(r)); });
	reckon(9, [&](int32_t* r) { return self->family_size(static_cast<int32_t*>(r)); });
	reckon(10, [&](int32_t* r) { return self->military(static_cast<int32_t*>(r)); });
	reckon(11, [&](int32_t* r) { return self->income(static_cast<int32_t*>(r)); });
	reckon(12, [&](int32_t* r) { return self->productivity(static_cast<int32_t*>(r)); });
}

// The demographics' colours are RGB555's: the originals ask jgl's IsRGB565
// (slot 0xb4) for each, even for black, which answers 0
// (jgl/include/jgl/surface.h, SurfaceFormat).
void civ3::Demographics::draw_statistics() {
	Demographics* self = this;
	Surface* surface = self;
	char* const temp = civ3::temp_str().ptr();
	const auto label = [&](uint32_t k) { return self->labels[static_cast<int32_t>(k)].ptr(); };
	const auto style = [&](uint32_t color) { civ3::engine::surface_set_style0(surface, color, ~0u, 2, 2); };
	const auto plain_font = [&] { civ3::engine::surface_set_font(surface, civ3::ui::font_get(0xa, 0), nullptr, nullptr, nullptr); };
	const auto append = [&](char* text) { civ3::temp_str().append(cstr::view(text)); };
	const auto append_space = [&] { civ3::temp_str().append(" "); };
	const auto draw_temp = [&](uint32_t x, uint32_t y) {
		civ3::engine::surface_draw_text_centered_at(surface, temp, x, y, civ3::temp_str().size());
	};
	constexpr uint32_t names_x = 0x26c, values_x = 0x31e, ranks_x = 0x39a;

	self->reckon();
	plain_font();
	civ3::temp_str()[0] = 0;
	append(label(ui::D::rank));
	style(0x80007c00u);
	draw_temp(ranks_x, 0x6e);
	plain_font();

	// What each row's value has before it and after it.
	static constexpr struct {
		bool dollars, space_after_dollars;
		uint32_t unit;
	} rows[ui::D::statistic_count] = {
	    {false, false, ui::D::percent}, {false, false, 0},           {true, false, ui::D::million}, {false, false, ui::D::megatons},
	    {false, false, ui::D::square_miles}, {false, false, ui::D::percent}, {false, false, ui::D::percent}, {false, false, ui::D::tons},
	    {false, false, ui::D::years},   {false, false, ui::D::children}, {false, false, ui::D::years},  {true, true, ui::D::per_capita},
	    {false, false, 0},
	};
	for (uint32_t k = 0; k < ui::D::statistic_count; ++k) {
		const uint32_t y = 0x98 + k * 0x2a;
		// The first in rank stands out.
		style(self->ranks[k] == 1 ? 0x800001d7u : 0x80000000u);
		civ3::temp_str()[0] = 0;
		append(label(ui::D::statistics + k));
		draw_temp(names_x, y);
		if (self->ranks[k] == -1) continue;
		civ3::temp_str()[0] = 0;
		if (rows[k].dollars) append(label(ui::D::dollars));
		if (rows[k].space_after_dollars) append_space();
		crt::write_decimal(temp + static_cast<int32_t>(civ3::temp_str().size()), civ3::ftol(static_cast<double>(self->values[k])));
		if (rows[k].unit) {
			append_space();
			append(label(rows[k].unit));
		}
		draw_temp(values_x, y);
		civ3::temp_str()[0] = 0;
		crt::write_decimal(static_cast<char*>(temp), self->ranks[k]);
		draw_temp(ranks_x, y);
	}
}

void civ3::Demographics::draw_headings() {
	Demographics* self = this;
	Surface* surface = self;
	char* const temp = civ3::temp_str().ptr();
	const auto label = [&](uint32_t k) { return self->labels[static_cast<int32_t>(k)].ptr(); };
	civ3::engine::surface_set_font(surface, civ3::ui::font_get(0x18, 0), nullptr, nullptr, nullptr);
	civ3::engine::surface_set_style0(surface, 0x80000000u, ~0u, 2, 2);
	const auto heading = [&](char* text, uint32_t x) {
		civ3::temp_str()[0] = 0;
		civ3::temp_str().assign(cstr::view(text));
		civ3::engine::text_spread(temp, 0x104, 0x20, 2);
		civ3::engine::surface_draw_text(surface, temp, x, 0x23, civ3::temp_str().size());
	};
	heading(label(ui::D::top_cities), 0x7a);
	heading(label(ui::D::title), 0x240);
	Button* exit = &self->exit;
	exit->create_button(static_cast<const char*>(nullptr), 0, 0x3b8, 0x2ce, 0x48, 0x30, self, 0u);
	for (uint32_t k = 0; k < 3; ++k) exit->images[k] = &civ3::advisor_close_sprites()[k];
	civ3::temp_str()[0] = 0;
	civ3::temp_str().assign(cstr::view((engine::text_buffer_check_ptr(&the_text_buffer(), text_labels()[ui::label_exit / sizeof(uint32_t)]))));
	exit->set_tooltip(static_cast<const char*>(temp));
	static_cast<::civ3::Window*>(exit)->refresh();
}

void civ3::Demographics::draw_cities() {
	Demographics* self = this;
	// The rectangles the jgl surface fills and the text is drawn in, on the
	// stack; the calls go below them.
	Clip rect_storage{};
	Clip* rect = &rect_storage;
	Surface* surface = self;
	char* const temp = civ3::temp_str().ptr();
	LineRenderer* gl = &the_line_renderer();
	const auto style = [&](uint32_t color) { civ3::engine::surface_set_style0(surface, color, ~0u, 2, 2); };
	const auto font = [&](uint32_t size) {
		civ3::engine::surface_set_font(surface, civ3::ui::font_get(size, 0), nullptr, nullptr, nullptr);
	};
	const auto set_rect = [&](int32_t left, int32_t top, int32_t right, int32_t bottom) {
		rect->left = left;
		rect->top = top;
		rect->right = right;
		rect->bottom = bottom;
	};
	const auto fill_rect = [&](uint32_t color, uint32_t alpha) {
		if (JglSurface* s = self->jgl_surface)
			s->tint(rect, static_cast<int32_t>(color), static_cast<int32_t>(alpha));
	};
	const auto text_in_rect = [&] {
		civ3::engine::surface_draw_text_in_rect(surface, temp, rect, civ3::temp_str().size());
	};
	const auto line = [&](int32_t x0, int32_t y0, int32_t x1, int32_t y1) {
		civ3::engine::opengl_draw_line(gl, x0, y0, x1, y1);
	};
	const auto owner_color = [&](City* city) { return player(city->owner)->color(); };
	civ3::engine::opengl_set_opacity(gl, 0xff);
	civ3::engine::opengl_set_color(gl, 0x80000000u);
	civ3::engine::opengl_set_line_width(gl, 1);
	for (uint32_t k = 0; k < 5; ++k) {
		const int32_t y = 0xbc + static_cast<int32_t>(k) * 0x7a;
		const int32_t id = self->best_cities[k];
		if (id == -1) continue;
		City* city(static_cast<City*>(the_city_list().object(id)));
		civ3::ui::draw_framed(city, surface, 0x89, y - 0x23, 0, 1, 1, 1);
		civ3::temp_str()[0] = 0;
		font(0xa);
		civ3::temp_str().assign(city->name.view());
		const int32_t half = static_cast<int32_t>(civ3::engine::surface_text_width(surface, temp)) / 2;
		const bool icon = static_cast<uint8_t>(city->has_hud_icon());
		const int32_t left = 0x6d - half, right = (icon ? 0x1c : 5) + half + 0x89, bottom = y + 0x15;
		line(left, y, right, y);
		line(left, y, left, bottom);
		line(right, y, right, bottom);
		line(left, bottom, right, bottom);
		const int32_t name_left = 0x85 - half, name_right = 0x8d + half;
		set_rect(name_left, y, name_right, y + 0xa);
		style(0x80007fffu);
		fill_rect(0x80000000u, 0x32);
		text_in_rect();
		set_rect(name_left, y + 0xa, name_right, y + 0xb);
		fill_rect(owner_color(city), 0x19);
		set_rect(name_left, y + 0xb, name_right, bottom);
		fill_rect(0x800024a5u, 0x19);
		set_rect(left, y, name_left, bottom);
		fill_rect(owner_color(city), 0x19);
		font(0x10);
		// The size in the colour of the food it has over.
		const int32_t surplus = city->yields[City::food_surplus];
		const uint32_t color = surplus > 0    ? 0x80007fffu
		                       : surplus == 0 ? 0x80007fe0u
		                                      : 0x80007c00u;
		style(color);
		civ3::temp_str()[0] = 0;
		crt::write_decimal(static_cast<char*>(temp), city->population.size);
		text_in_rect();
		if (icon) {
			set_rect(name_right, y, half + 0xa5, bottom);
			fill_rect(owner_color(city), 0x19);
			civ3::ui::draw_hud_icon(city, surface, half + 0x8f, y + 2);
		}
		// Its wonders, eight to a row.
		const auto buildings = civ3::the_scenario().buildings;
		int32_t wonders = 0;
		for (int32_t b = 0; b < civ3::the_scenario().building_count; ++b) {
			if (!(buildings[b].characteristics & 4) || !city->has_improvement(b, true))
				continue;
			Civilopedia* pedia = &the_civilopedia();
			const int32_t entry = pedia->linked_entry(b, CivilopediaEntry::great_wonder);
			pedia->entry(entry)->draw_icon(wonders % 8 * 0x21 + 0xe6, y - 0xbc + wonders / 8 * 0x21 + 0x64, self);
			++wonders;
		}
	}
}

void civ3::Demographics::paint() {
	Demographics* self = this;
	Surface* surface = self;
	civ3::engine::opengl_init(&the_line_renderer(), surface);
	civ3::engine::sprite_draw(static_cast<civ3::Sprite*>(self->background), surface, 0, 0, nullptr);
	self->draw_headings();
	self->draw_cities();
	self->draw_statistics();
}

int32_t civ3::Demographics::on_key(int32_t, int32_t key) {
	Demographics* self = this;
	const bool leave = key == 0xd || key == 0x1b;
	if (!leave && (key < 0x70 || key > 0x79)) return 1;
	if (leave) civ3::game::play_sound_effect(0x15);
	if (self->background) static_cast<Sprite*>(self->background)->delete_with(1);
	static_cast<::civ3::Window*>(self)->end_modal();
	static_cast<::civ3::Window*>(self)->close();
	civ3::engine::form_reset(static_cast<civ3::Form*>(self));
	if (!leave) self->key_after = key;
	return 1;
}

void civ3::Demographics::button(int32_t id) {
	Demographics* self = this;
	if (id) return;
	static_cast<::civ3::Window*>(self)->end_modal();
	static_cast<::civ3::Window*>(self)->close();
	civ3::engine::form_reset(static_cast<civ3::Form*>(self));
	if (self->background) static_cast<Sprite*>(self->background)->delete_with(1);
}

void civ3::Demographics::rank_cities() {
	Demographics* self = this;
	auto& best = self->best_cities;
	for (uint32_t k = 0; k < 5; ++k) best[k] = -1;
	IdList* cities = &the_city_list();
	// Its owner's culture in it.
	const auto culture = [](City* city) -> decltype(auto) { return city->culture[city->owner]; };
	for (int32_t id = 0; id <= cities->last; ++id) {
		City* at = static_cast<City*>(cities->object(id));
		if (!at) continue;
		City* city = at;
		for (uint32_t k = 0; k < 5; ++k) {
			if (best[k] == -1) {
				best[k] = id;
				break;
			}
			City* other(static_cast<City*>(cities->object(best[k])));
			if (culture(city) < culture(other) ||
			    (culture(city) == culture(other) && city->population.size < other->population.size))
				continue;
			for (uint32_t j = 4; j > k; --j) best[static_cast<int32_t>(j)] = best[static_cast<int32_t>(j - 1)];
			best[k] = id;
			break;
		}
	}
}

void civ3::Demographics::show() {
	Demographics* self = this;
	// The surface and the text reader, where the original's frame has them;
	// the calls go below its frame.

	Surface surface_storage{};
	Surface* surface = &surface_storage;
	TextReader reader_storage{};
	TextReader* reader = &reader_storage;
	civ3::engine::surface_construct(surface);
	civ3::engine::text_reader_construct(reader);
	if (civ3::net::is_multiplayer() &&
	    civ3::engine::window_shown(&the_right_click_menu()))
		civ3::ui::window_dismiss(&the_right_click_menu());
	civ3::engine::text_reader_init(reader, 0x104);
	const auto resolve = [&](const char* name) {
		return civ3::the_scenario().resolve(static_cast<const char*>(name), true);
	};
	if (!civ3::engine::text_reader_open(reader, resolve(::civ3::image_strings::labels_file()), ::source_literals::str_demo_win.ptr())) {
		for (uint32_t k = 0; k < 25; ++k) {
			char* const line = civ3::engine::text_reader_read_line(reader);
			platform::cp1252::copy_bounded(civ3::host_buffer(self->labels[k].ptr()), civ3::host_text(line), 0x104);
		}
	}
	civ3::engine::text_reader_close(reader);
	void* const block = crt::operator_new(Sprite::size);
	self->background = block ? civ3::engine::sprite_construct(static_cast<Sprite*>(block))
	                          : nullptr;
	self->key_after = 0;
	civ3::game::play_sound_effect(0x15);
	civ3::engine::pcx_read(surface, resolve(::source_literals::str_art_demographics.ptr()), nullptr, 0, 0x100, 1);
	civ3::engine::sprite_copy_surface(static_cast<civ3::Sprite*>(self->background), surface, 0, 0, 0x400, 0x300, 1, 1);
	const auto centred = [](int32_t screen, int32_t size) { return (screen - size) / 2; };
	civ3::engine::window_create(static_cast<civ3::Form*>(self), centred(civ3::the_scenario().screen_width, 0x400), centred(civ3::the_scenario().screen_height, 0x300), 0x400, 0x300, static_cast<const char*>(nullptr), 0x20, static_cast<civ3::Window*>(&civ3::the_main_screen()), nullptr, nullptr);
	self->rank_cities();
	ui::window_open(static_cast<Window*>(self), 0u);
	civ3::ui::close_popups(false);
	static_cast<::civ3::Window*>(self)->run(0, 0, 0);
	if (const int32_t key = self->key_after) {
		platform::window::post_key_down(static_cast<platform::input::Key>(key));
		self->key_after = 0;
	}
	civ3::engine::text_reader_base_destruct(reader);
	civ3::engine::surface_destruct(surface);
}

namespace civ3::ui {

// Its form and its button (0x1f5c), and its vtables.
Demographics* demographics_construct(Demographics* self) {
	civ3::engine::form_construct(static_cast<civ3::Form*>(self));
	construct_button(&self->exit);
	new (static_cast<civ3::Form*>(self)) civ3::Demographics;
	return self;
}

} // namespace civ3::ui

void civ3::Demographics::destruct() {
	Demographics* self = this;
	new (static_cast<civ3::Form*>(self)) civ3::Demographics;
	ui::button_destruct(&self->exit);
	civ3::engine::form_destruct(static_cast<civ3::Form*>(self));
}

void civ3::Demographics::delete_instance(uint32_t a0) {
	Demographics* self = this;
	uint32_t flags = a0;
	destruct();
	if (flags & 1) crt::operator_delete(self);
}

void civ3::Demographics::delete_owned(uint32_t a0) {
	Surface* surface = static_cast<civ3::Surface*>(this);
	reinterpret_cast<Demographics*>(Form::from_surface(surface))->Demographics::delete_instance(a0);
}

