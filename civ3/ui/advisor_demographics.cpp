// The demographics screen (civ3/include/civ3/ui/advisor_demographics.h).
//
// The statistics' floats are the original's x87 at Windows' 53 bits: a double
// reckoned and stored as a float, each comparison with the double unrounded.

#include "civ3/engine/window_graphics.h"
#include "civ3/ui/native/ui_styles.h"
#include "civ3/engine/native/text_alignment.h"
#include "civ3/engine/native/text_flow.h"
#include "civ3/engine/native/text_markup.h"
#include "civ3/ui/popup.h"
#include "civ3/engine/native/drawing.h"
#include "civ3/image_strings.h"
#include "civ3/engine/files.h"
#include "civ3/engine/native/surface.h"
#include "civ3/engine/native/text_helpers.h"
#include "civ3/engine/native/window_create.h"
#include "civ3/game/audio.h"
#include "civ3/engine/native/files.h"
#include "civ3/engine/native/form.h"
#include "civ3/engine/native/lines.h"
#include "civ3/engine/native/sprites.h"
#include "civ3/engine/native/text_fields.h"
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
#include "platform/cp1252.h"
#include "civ3/ui/advisor_demographics.h"
#include "civ3/ui/front_end.h"
#include "civ3/guest/bytes.h"
#include "civ3/guest/frame.h"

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

namespace civ3::ui {

namespace {

using D = Demographics;
using PerPlayerF = std::array<float, 32>;
using PerPlayerI = std::array<int32_t, 32>;

constexpr uint32_t label_exit = 0x6f0;  // "Exit"
// A jgl surface's fill of a rectangle at an alpha.

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

int32_t me() { return civ3::the_main_screen().screen_player().get(); }

// Each city of the game, in the list's order.
template <class Fn> void each_city(Fn fn) {
	const IdList cities = the_city_list();
	for (int32_t id = 0; id <= cities.last(); ++id)
		if (const City city = cities.at_address<City>(cities.object(id))) fn(city);
}

// The others ranked with the screen's player: in the game, past the
// barbarians.
bool ranked(int32_t p) {
	const uint32_t id = u32(player(p).id());
	return (the_game().player_bits() & (1u << (id & 31))) && p != me() && id != 0;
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
	const Map map = the_map();
	for (int32_t i = 0; i < map.tile_count(); ++i) {
		const auto tile = [&] { return map::tile(map, i); };
		if (tile().get_territory()) fn(tile);
	}
}

int32_t territory(Tile tile) { return tile.get_territory(); }

// Plain double compares: false for NaN, matching the original's fcom checks.
bool above(double a, double b) { return a > b; }
bool below(double a, double b) { return a < b; }

double at_most_99(float v) { return below(v, 99.0) ? static_cast<double>(v) : 99.0; }

// A building's part in literacy and life expectancy.
constexpr double a_third = 0x1.5555555555555p-2;

} // namespace

double demographics_approval(D, gaddr<int32_t> rank) {
	PerPlayerF rate{};
	PerPlayerI citizens{};
	each_city([&](City city) {
		const int32_t size = city.population().size();
		citizens[city.owner()] += size;
		const int32_t idle = civ3::cities::citizens_in_mood(city, 2);
		const int32_t content = civ3::cities::citizens_in_mood(city, 0);
		float& r = rate[city.owner()];
		r = static_cast<float>(static_cast<double>(size - idle + content) + r);
	});
	const int32_t mine = me();
	const float own = static_cast<float>(static_cast<double>(rate[u32(mine)]) * 50.0 /
	                                     static_cast<double>(std::max(citizens[u32(mine)], 1)));
	deref(rank) = rank_where([&](int32_t p) {
		return above(static_cast<double>(rate[u32(p)]) * 50.0 / static_cast<double>(citizens[u32(p)]), own);
	});
	return own;
}

double demographics_population(D, gaddr<int32_t> rank) {
	PerPlayerF people{};
	each_city([&](City city) {
		const double size = static_cast<float>(city.population().size().get());
		const int32_t factor = static_cast<int32_t>(
		    static_cast<uint32_t>(civ3::players::food_cost_factor(player(city.owner()), false)));
		if (!factor) divide_error("demographics_population");
		const int32_t stored = static_cast<int32_t>(u32(city.food()) * 10000u) / factor;
		float& v = people[city.owner()];
		v = static_cast<float>(static_cast<double>(stored) + (size + 1.0) * size * 0.5 * 10000.0 + v);
	});
	const float own = people[u32(me())];
	deref(rank) = rank_where([&](int32_t p) { return above(people[u32(p)], own); });
	return own;
}

double demographics_gnp(D, gaddr<int32_t> rank) {
	PerPlayerF gnp{};
	for (int32_t p = 0; p < 32; ++p)
		if (the_game().player_bits() & (1u << (u32(player(p).id()) & 31)))
			gnp[u32(p)] = static_cast<float>(civ3::players::gnp(player(p)));
	const float own = gnp[u32(me())];
	deref(rank) = rank_where([&](int32_t p) { return above(gnp[u32(p)], own); });
	return own;
}

double demographics_goods(D, gaddr<int32_t> rank) {
	PerPlayerF goods{};
	each_city([&](City city) {
		float& v = goods[city.owner()];
		v = static_cast<float>(static_cast<double>(city.yields()[City::shields_net].get()) + v);
	});
	const float own = goods[u32(me())];
	deref(rank) = rank_where([&](int32_t p) { return above(goods[u32(p)], own); });
	return own;
}

double demographics_land(D, gaddr<int32_t> rank) {
	PerPlayerI tiles{};
	each_held_tile([&](auto tile) { ++tiles[u32(territory(tile()))]; });
	const int32_t own = tiles[u32(me())];
	deref(rank) = rank_where([&](int32_t p) { return tiles[u32(p)] > own; });
	return static_cast<double>(static_cast<int32_t>(u32(own) * 100u));
}

double demographics_literacy(D, gaddr<int32_t> rank) {
	std::array<uint8_t, 32> has_university{}, checked{};
	PerPlayerI people{};
	PerPlayerF literate{};
	each_city([&](City city) {
		const uint32_t owner = city.owner();
		const int32_t size = city.population().size();
		people[owner] += size;
		const auto buildings = civ3::the_scenario().buildings();
		for (int32_t b = 0; b < civ3::the_scenario().building_count().get(); ++b) {
			const biq::Building rec = buildings[u32(b)];
			if (!(rec.characteristics() & 0x20)) continue;
			if (cities::has_improvement(city, b, true) && !cities::improvement_obsolete(city, b)) {
				const double part = rec.characteristics() & 4 ? 1.0 : rec.characteristics() & 8 ? 0.5 : a_third;
				literate[owner] = static_cast<float>(static_cast<double>(size) * part + literate[owner]);
			}
			if (!checked[owner] && (rec.characteristics() & 4) &&
			    players::has_tech(player(owner), rec.required_tech())) {
				has_university[owner] = 1;
				checked[owner] = 1;
			}
		}
	});
	for (uint32_t p = 0; p < 32; ++p)
		if (has_university[p])
			literate[p] = static_cast<float>(static_cast<double>(people[p]) * 3.0 * 0.01 + literate[p]);
	const uint32_t mine = u32(me());
	const float rate = static_cast<float>(literate[mine] / static_cast<double>(std::max(people[mine], 1)));
	const float own = static_cast<float>(static_cast<double>(rate) * 100.0);
	deref(rank) = rank_where([&](int32_t p) {
		return above(literate[u32(p)] / static_cast<double>(std::max(people[u32(p)], 1)) * 100.0, own);
	});
	return at_most_99(own);
}

double demographics_disease(D, gaddr<int32_t> rank) {
	PerPlayerI tiles{};
	PerPlayerF sick{};
	each_held_tile([&](auto tile) {
		++tiles[u32(territory(tile()))];
		// The jungle's and the marsh's [guess].
		if (tile().terrain_type() == 8 || tile().terrain_type() == 4) {
			float& v = sick[u32(territory(tile()))];
			v = static_cast<float>(static_cast<double>(v) + 1.0);
		}
	});
	const auto share = [&](uint32_t p) {
		return static_cast<double>(sick[p]) * 100.0 / static_cast<double>(std::max(tiles[p], 1));
	};
	const float own = static_cast<float>(share(u32(me())));
	deref(rank) = rank_where([&](int32_t p) { return below(share(u32(p)), own); });
	return own;
}

double demographics_pollution(D, gaddr<int32_t> rank) {
	PerPlayerF dirty{};
	each_held_tile([&](auto tile) {
		if (!tile().has_pollution(0)) return;
		float& v = dirty[u32(territory(tile()))];
		v = static_cast<float>(static_cast<double>(v) + 1.0);
	});
	const float own = dirty[u32(me())];
	deref(rank) = rank_where([&](int32_t p) { return below(dirty[u32(p)], own); });
	return own;
}

double demographics_life_expectancy(D, gaddr<int32_t> rank) {
	PerPlayerF people{}, helped{};
	each_city([&](City city) {
		const uint32_t owner = city.owner();
		const auto add = [&](float& v, double part) {
			v = static_cast<float>(static_cast<double>(city.population().size().get()) * part + v);
		};
		add(people[owner], 1.0);
		const auto buildings = civ3::the_scenario().buildings();
		for (int32_t b = 0; b < civ3::the_scenario().building_count().get(); ++b) {
			if (!cities::has_improvement(city, b, true) || cities::improvement_obsolete(city, b))
				continue;
			const biq::Building rec = buildings[u32(b)];
			if (rec.flags() & 0x200) add(helped[owner], a_third);
			if (rec.wonder_flags() & 0x200) add(helped[owner], 1.0);
			if (rec.flags() & 0x800) add(helped[owner], a_third);
			if (rec.flags() & 0x1000) add(helped[owner], a_third);
		}
	});
	const auto people_of = [&](uint32_t p) { return below(people[p], 1.0) ? 1.0 : static_cast<double>(people[p]); };
	const uint32_t mine = u32(me());
	const float own = static_cast<float>(helped[mine] / people_of(mine) * 80.0 + 20.0);
	deref(rank) = rank_where([&](int32_t p) {
		return above(80.0 / people_of(u32(p)) * helped[u32(p)] + 20.0, own);
	});
	return at_most_99(own);
}

double demographics_family_size(D, gaddr<int32_t> rank) {
	PerPlayerF children{};
	PerPlayerI cities{};
	each_city([&](City city) {
		++cities[city.owner()];
		const double half = static_cast<double>(city.yields()[City::food_surplus].get()) * 0.5;
		float& v = children[city.owner()];
		v = static_cast<float>(v + (above(half, 1.0) ? half : 1.0));
	});
	const auto mean = [&](uint32_t p) { return static_cast<double>(children[p]) / static_cast<double>(cities[p]); };
	const float own = static_cast<float>(mean(u32(me())));
	deref(rank) = rank_where([&](int32_t p) { return above(mean(u32(p)), own); });
	return own;
}

double demographics_military(D, gaddr<int32_t> rank) {
	PerPlayerF units{};
	PerPlayerI people{};
	for (int32_t p = 0; p < 32; ++p)
		if (the_game().player_bits() & (1u << (u32(player(p).id()) & 31)))
			units[u32(p)] = static_cast<float>(player(p).military_unit_count().get());
	each_city([&](City city) { people[city.owner()] += city.population().size(); });
	const auto per_person = [&](uint32_t p) {
		return static_cast<double>(units[p]) * 10.0 / static_cast<double>(std::max(people[p], 1));
	};
	const float own = static_cast<float>(per_person(u32(me())));
	deref(rank) = rank_where([&](int32_t p) { return above(per_person(u32(p)), own); });
	return own;
}

double demographics_income(D, gaddr<int32_t> rank) {
	PerPlayerF income{};
	PerPlayerI people{};
	each_city([&](City city) {
		const uint32_t owner = city.owner();
		const int32_t size = city.population().size();
		const int32_t goods = civ3::the_scenario().resource_count();
		if (goods > 0) {
			double sum = income[owner];
			for (int32_t g = 0; g < goods; ++g)
				if (city.resources() & (1u << (g & 31))) sum += static_cast<double>(size);
			income[owner] = static_cast<float>(sum);
		}
		income[owner] = static_cast<float>(static_cast<double>(size) + income[owner]);
		people[owner] += size;
	});
	const auto per_person = [&](uint32_t p) { return static_cast<double>(income[p]) / static_cast<double>(people[p]); };
	const float own = static_cast<float>(per_person(u32(me())));
	deref(rank) = rank_where([&](int32_t p) { return above(per_person(u32(p)), own); });
	return own;
}

double demographics_productivity(D, gaddr<int32_t> rank) {
	PerPlayerI output{};
	each_city([&](City city) {
		output[city.owner()] += city.yields()[City::commerce_net].get() + city.yields()[City::shields_net].get() +
		                        city.yields()[City::food_surplus].get();
	});
	const int32_t own = output[u32(me())];
	deref(rank) = rank_where([&](int32_t p) { return output[u32(p)] > own; });
	return static_cast<double>(own);
}

void demographics_reckon(D self) {
	const auto reckon = [&](uint32_t k, auto statistic) {
		const gaddr<int32_t> rank = self.ranks()[k].ptr();
		self.values()[k] = static_cast<float>(statistic(rank));
	};
	reckon(0, [&](gaddr<int32_t> r) { return demographics_approval(self, gaddr<int32_t>(r)); });
	reckon(1, [&](gaddr<int32_t> r) { return demographics_population(self, gaddr<int32_t>(r)); });
	reckon(2, [&](gaddr<int32_t> r) { return demographics_gnp(self, gaddr<int32_t>(r)); });
	reckon(3, [&](gaddr<int32_t> r) { return demographics_goods(self, gaddr<int32_t>(r)); });
	reckon(4, [&](gaddr<int32_t> r) { return demographics_land(self, gaddr<int32_t>(r)); });
	reckon(5, [&](gaddr<int32_t> r) { return demographics_literacy(self, gaddr<int32_t>(r)); });
	reckon(6, [&](gaddr<int32_t> r) { return demographics_disease(self, gaddr<int32_t>(r)); });
	reckon(7, [&](gaddr<int32_t> r) { return demographics_pollution(self, gaddr<int32_t>(r)); });
	reckon(8, [&](gaddr<int32_t> r) { return demographics_life_expectancy(self, gaddr<int32_t>(r)); });
	reckon(9, [&](gaddr<int32_t> r) { return demographics_family_size(self, gaddr<int32_t>(r)); });
	reckon(10, [&](gaddr<int32_t> r) { return demographics_military(self, gaddr<int32_t>(r)); });
	reckon(11, [&](gaddr<int32_t> r) { return demographics_income(self, gaddr<int32_t>(r)); });
	reckon(12, [&](gaddr<int32_t> r) { return demographics_productivity(self, gaddr<int32_t>(r)); });
}

// The demographics' colours are RGB555's: the originals ask jgl's IsRGB565
// (slot 0xb4) for each, even for black, which answers 0
// (jgl/include/jgl/surface.h, SurfaceFormat).
void demographics_draw_statistics(D self) {
	const Surface surface = self.form().surface();
	const gaddr<char> temp = civ3::temp_str().ptr();
	const auto label = [&](uint32_t k) { return self.labels()[k].ptr(); };
	const auto style = [&](uint32_t color) { civ3::engine::surface_set_style0(surface, color, ~0u, 2, 2); };
	const auto plain_font = [&] { civ3::engine::surface_set_font(surface, civ3::ui::font_get(0xa, 0), civ3::DrawingFont::none(), civ3::DrawingFont::none(), civ3::DrawingFont::none()); };
	const Bytes buffer(temp);
	const auto append = [&](gaddr<char> text) { buffer.strcat(Bytes(text)); };
	const auto append_space = [&] { buffer.strcat(" "); };
	const auto draw_temp = [&](uint32_t x, uint32_t y) {
		civ3::engine::surface_draw_text_centered_at(surface, temp, x, y, Bytes(temp).str().size());
	};
	constexpr uint32_t names_x = 0x26c, values_x = 0x31e, ranks_x = 0x39a;

	demographics_reckon(self);
	plain_font();
	civ3::temp_str().bytes()[0] = 0;
	append(label(D::rank));
	style(0x80007c00u);
	draw_temp(ranks_x, 0x6e);
	plain_font();

	// What each row's value has before it and after it.
	static constexpr struct {
		bool dollars, space_after_dollars;
		uint32_t unit;
	} rows[D::statistic_count] = {
	    {false, false, D::percent}, {false, false, 0},           {true, false, D::million}, {false, false, D::megatons},
	    {false, false, D::square_miles}, {false, false, D::percent}, {false, false, D::percent}, {false, false, D::tons},
	    {false, false, D::years},   {false, false, D::children}, {false, false, D::years},  {true, true, D::per_capita},
	    {false, false, 0},
	};
	for (uint32_t k = 0; k < D::statistic_count; ++k) {
		const uint32_t y = 0x98 + k * 0x2a;
		// The first in rank stands out.
		style(self.ranks()[k] == 1 ? 0x800001d7u : 0x80000000u);
		civ3::temp_str().bytes()[0] = 0;
		append(label(D::statistics + k));
		draw_temp(names_x, y);
		if (self.ranks()[k] == -1) continue;
		civ3::temp_str().bytes()[0] = 0;
		if (rows[k].dollars) append(label(D::dollars));
		if (rows[k].space_after_dollars) append_space();
		crt::write_decimal(((buffer + static_cast<uint32_t>(buffer.str().size())).ptr()).as<char>(), civ3::ftol(static_cast<double>(self.values()[k].get())));
		if (rows[k].unit) {
			append_space();
			append(label(rows[k].unit));
		}
		draw_temp(values_x, y);
		civ3::temp_str().bytes()[0] = 0;
		crt::write_decimal(temp.as<char>(), self.ranks()[k]);
		draw_temp(ranks_x, y);
	}
}

void demographics_draw_headings(D self) {
	const Surface surface = self.form().surface();
	const gaddr<char> temp = civ3::temp_str().ptr();
	const auto label = [&](uint32_t k) { return self.labels()[k].ptr(); };
	civ3::engine::surface_set_font(surface, civ3::ui::font_get(0x18, 0), civ3::DrawingFont::none(), civ3::DrawingFont::none(), civ3::DrawingFont::none());
	civ3::engine::surface_set_style0(surface, 0x80000000u, ~0u, 2, 2);
	const auto heading = [&](gaddr<char> text, uint32_t x) {
		civ3::temp_str().bytes()[0] = 0;
		Bytes(temp).strcpy(Bytes(text));
		civ3::engine::text_spread(temp, 0x104, 0x20, 2);
		civ3::engine::surface_draw_text(surface, temp, x, 0x23, Bytes(temp).str().size());
	};
	heading(label(D::top_cities), 0x7a);
	heading(label(D::title), 0x240);
	const Button exit = self.exit();
	button_create(exit, gaddr<const char>(nullptr), 0, 0x3b8, 0x2ce, 0x48, 0x30, self.ptr(), 0u);
	for (uint32_t k = 0; k < 3; ++k) exit.images()[k] = civ3::advisor_close_sprites()[k];
	civ3::temp_str().bytes()[0] = 0;
	Bytes(temp).strcpy(Bytes(engine::text_buffer_check_ptr(the_text_buffer(), text_labels()[label_exit / sizeof(uint32_t)].get())));
	button_set_tooltip(exit, gaddr<const char>(temp));
	exit.as<::civ3::Window>().refresh();
}

void demographics_draw_cities(D self) {
	// The rectangles the jgl surface fills and the text is drawn in, on the
	// stack; the calls go below them.
	civ3::storage_t<Clip> rect_storage{};
	const Clip rect = civ3::local_view<Clip>(rect_storage);
	const Surface surface = self.form().surface();
	const gaddr<char> temp = civ3::temp_str().ptr();
	const LineRenderer gl = the_line_renderer();
	const auto style = [&](uint32_t color) { civ3::engine::surface_set_style0(surface, color, ~0u, 2, 2); };
	const auto font = [&](uint32_t size) {
		civ3::engine::surface_set_font(surface, civ3::ui::font_get(size, 0), civ3::DrawingFont::none(), civ3::DrawingFont::none(), civ3::DrawingFont::none());
	};
	const auto set_rect = [&](int32_t left, int32_t top, int32_t right, int32_t bottom) {
		rect.left() = left;
		rect.top() = top;
		rect.right() = right;
		rect.bottom() = bottom;
	};
	const auto fill_rect = [&](uint32_t color, uint32_t alpha) {
		if (const JglSurface s = *self.form().surface().jgl_surface())
			s.tint(rect, static_cast<int32_t>(color), static_cast<int32_t>(alpha));
	};
	const auto text_in_rect = [&] {
		civ3::engine::surface_draw_text_in_rect(surface, temp, rect, Bytes(temp).str().size());
	};
	const auto line = [&](int32_t x0, int32_t y0, int32_t x1, int32_t y1) {
		civ3::engine::opengl_draw_line(gl, x0, y0, x1, y1);
	};
	const auto owner_color = [&](City city) { return civ3::players::color(player(city.owner())); };
	civ3::engine::opengl_set_opacity(gl, 0xff);
	civ3::engine::opengl_set_color(gl, 0x80000000u);
	civ3::engine::opengl_set_line_width(gl, 1);
	for (uint32_t k = 0; k < 5; ++k) {
		const int32_t y = 0xbc + static_cast<int32_t>(k) * 0x7a;
		const int32_t id = self.best_cities()[k];
		if (id == -1) continue;
		const City city(the_city_list().object(id).as<City>());
		civ3::cities::draw_framed(city, surface, 0x89, y - 0x23, 0, 1, 1, 1);
		civ3::temp_str().bytes()[0] = 0;
		font(0xa);
		Bytes(temp).strcpy(civ3::bytes_of(city.name()));
		const int32_t half = static_cast<int32_t>(civ3::engine::surface_text_width(surface, temp)) / 2;
		const bool icon = static_cast<uint8_t>(civ3::cities::has_hud_icon(city));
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
		const int32_t surplus = city.yields()[City::food_surplus];
		const uint32_t color = surplus > 0    ? 0x80007fffu
		                       : surplus == 0 ? 0x80007fe0u
		                                      : 0x80007c00u;
		style(color);
		civ3::temp_str().bytes()[0] = 0;
		crt::write_decimal(temp.as<char>(), city.population().size());
		text_in_rect();
		if (icon) {
			set_rect(name_right, y, half + 0xa5, bottom);
			fill_rect(owner_color(city), 0x19);
			civ3::cities::draw_hud_icon(city, surface, half + 0x8f, y + 2);
		}
		// Its wonders, eight to a row.
		const auto buildings = civ3::the_scenario().buildings();
		int32_t wonders = 0;
		for (int32_t b = 0; b < civ3::the_scenario().building_count().get(); ++b) {
			if (!(buildings[u32(b)].characteristics() & 4) || !cities::has_improvement(city, b, true))
				continue;
			const Civilopedia pedia = civ3::the_civilopedia();
			const int32_t entry = civilopedia_link(pedia, b, CivilopediaEntry::great_wonder);
			pedia.entry(entry).draw_icon(wonders % 8 * 0x21 + 0xe6, y - 0xbc + wonders / 8 * 0x21 + 0x64, self.form());
			++wonders;
		}
	}
}

void demographics_draw(D self) {
	const Surface surface = self.form().surface();
	civ3::engine::opengl_init(the_line_renderer(), surface);
	civ3::engine::sprite_draw(civ3::Sprite(self.background()), surface, 0, 0, civ3::Palette::none());
	demographics_draw_headings(self);
	demographics_draw_cities(self);
	demographics_draw_statistics(self);
}

int32_t demographics_key(D self, int32_t, int32_t key) {
	const bool leave = key == 0xd || key == 0x1b;
	if (!leave && (key < 0x70 || key > 0x79)) return 1;
	if (leave) civ3::game::play_sound_effect(0x15);
	if (self.background()) Sprite(self.background()).delete_with(1);
	self.as<::civ3::Window>().end_modal();
	self.as<::civ3::Window>().close();
	civ3::engine::form_reset(self.as<civ3::Form>());
	if (!leave) self.key_after() = key;
	return 1;
}

void demographics_button(D self, int32_t id) {
	if (id) return;
	self.as<::civ3::Window>().end_modal();
	self.as<::civ3::Window>().close();
	civ3::engine::form_reset(self.as<civ3::Form>());
	if (self.background()) Sprite(self.background()).delete_with(1);
}

void demographics_rank_cities(Demographics self) {
	const civ3::Array<civ3::Field<int32_t>, 5> best = self.best_cities();
	for (uint32_t k = 0; k < 5; ++k) best[k] = -1;
	const IdList cities = the_city_list();
	// Its owner's culture in it.
	const auto culture = [](City city) { return city.culture()[city.owner()].get(); };
	for (int32_t id = 0; id <= cities.last(); ++id) {
		const City at = cities.at_address<City>(cities.object(id));
		if (!at) continue;
		const City city = at;
		for (uint32_t k = 0; k < 5; ++k) {
			if (best[k] == -1) {
				best[k] = id;
				break;
			}
			const City other(cities.object(best[k]).as<City>());
			if (culture(city) < culture(other) ||
			    (culture(city) == culture(other) && city.population().size() < other.population().size()))
				continue;
			for (uint32_t j = 4; j > k; --j) best[j] = best[j - 1].get();
			best[k] = id;
			break;
		}
	}
}

void demographics_show(Demographics self) {
	// The surface and the text reader, where the original's frame has them;
	// the calls go below its frame.

	civ3::storage_t<Surface> surface_storage{};
	const Surface surface = civ3::local_view<Surface>(surface_storage);
	civ3::storage_t<TextReader> reader_storage{};
	const TextReader reader = civ3::local_view<TextReader>(reader_storage);
	civ3::engine::surface_construct(surface);
	civ3::engine::text_reader_construct(reader);
	if (civ3::net::is_multiplayer() &&
	    civ3::engine::window_shown(civ3::the_right_click_menu().form().window()))
		civ3::ui::window_dismiss(civ3::the_right_click_menu().form().window());
	civ3::engine::text_reader_init(reader, 0x104);
	const auto resolve = [&](gaddr<const char> name) {
		return paths::scenario_resolve(civ3::the_scenario(), gaddr<const char>(name), true);
	};
	if (!civ3::engine::text_reader_open(reader, resolve(::civ3::image_strings::labels_file().get()), ::source_literals::str_demo_win.ptr())) {
		for (uint32_t k = 0; k < 25; ++k) {
			const gaddr<char> line = civ3::engine::text_reader_read_line(reader);
			platform::cp1252::copy_bounded(civ3::host_buffer(self.labels()[k].ptr()), civ3::host_text(line), 0x104);
		}
	}
	civ3::engine::text_reader_close(reader);
	const gaddr<void> block = crt::operator_new(Sprite::size);
	self.background() = block ? civ3::engine::sprite_construct(Sprite(block.as<Sprite>())).ptr()
	                          : nullptr;
	self.key_after() = 0;
	civ3::game::play_sound_effect(0x15);
	civ3::engine::pcx_read(surface, resolve(::source_literals::str_art_demographics.ptr()), civ3::Palette::none(), 0, 0x100, 1);
	civ3::engine::sprite_copy_surface(civ3::Sprite(self.background()), surface, 0, 0, 0x400, 0x300, 1, 1);
	const auto centred = [](int32_t screen, int32_t size) { return (screen - size) / 2; };
	civ3::engine::window_create(self.as<civ3::Form>(), centred(civ3::the_scenario().screen_width(), 0x400), centred(civ3::the_scenario().screen_height(), 0x300), 0x400, 0x300, civ3::gaddr<const char>(nullptr), 0x20, civ3::the_main_screen().as<civ3::Window>(), civ3::Window::none(), civ3::engine::WindowFrameMetrics::none());
	demographics_rank_cities(self);
	window_open(self.as<Window>(), 0u);
	civ3::ui::close_popups(false);
	self.as<::civ3::Window>().run(0, 0, 0);
	if (const int32_t key = self.key_after()) {
		const uint32_t window = civ3::engine::window_graphics()->window_handle();
		platform::timer::post(window, 0x100, u32(key), 0);
		self.key_after() = 0;
	}
	reader.vtable() = CIV3_VTABLE(text_reader_vtable);
	civ3::engine::text_reader_base_destruct(reader);
	civ3::engine::surface_destruct(surface);
}

// Its form and its button (0x1f5c), and its vtables.
Demographics demographics_construct(Demographics self) {
	civ3::engine::form_construct(self.as<civ3::Form>());
	construct_button(self.exit());
	set_form_vtables(self.as<civ3::Form>(), CIV3_VTABLE(demographics_vtable), CIV3_VTABLE(demographics_part_vtable));
	return self;
}
void demographics_destruct(Demographics self) {
	set_form_vtables(self.as<civ3::Form>(), CIV3_VTABLE(demographics_vtable), CIV3_VTABLE(demographics_part_vtable));
	destruct_button_inline(self.exit());
	civ3::engine::form_destruct(self.as<civ3::Form>());
}

D demographics_delete(D self, uint32_t flags) {
	demographics_destruct(self);
	if (flags & 1) crt::operator_delete(self.ptr());
	return self;
}

D demographics_surface_delete(Surface surface, uint32_t flags) {
	return demographics_delete(Form::from_surface(surface).as<D>(), flags);
}

} // namespace civ3::ui

