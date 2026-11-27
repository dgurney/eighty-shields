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

CIV3_HAND_WRITTEN(surface_set_font);
CIV3_HAND_WRITTEN(surface_set_style0);
CIV3_HAND_WRITTEN(surface_text_width);
CIV3_HAND_WRITTEN(surface_draw_text);
CIV3_HAND_WRITTEN(surface_draw_text_in_rect);
CIV3_HAND_WRITTEN(surface_draw_text_centered_at);
CIV3_HAND_WRITTEN(sprite_draw);
CIV3_HAND_WRITTEN(play_sound_effect);
CIV3_HAND_WRITTEN(player_color);
CIV3_HAND_WRITTEN(city_has_hud_icon);
CIV3_HAND_WRITTEN(city_draw_hud_icon);
CIV3_HAND_WRITTEN(city_citizens_in_mood);
CIV3_HAND_WRITTEN(player_food_cost_factor);
CIV3_HAND_WRITTEN(player_gnp);
CIV3_HAND_WRITTEN(opengl_init);
CIV3_HAND_WRITTEN(opengl_set_opacity);
CIV3_HAND_WRITTEN(opengl_set_color);
CIV3_HAND_WRITTEN(opengl_set_line_width);
CIV3_HAND_WRITTEN(opengl_draw_line);
CIV3_HAND_WRITTEN(text_spread);
CIV3_HAND_WRITTEN(form_reset);
CIV3_HAND_WRITTEN(text_buffer_check_ptr);
CIV3_HAND_WRITTEN(close_popups);
CIV3_HAND_WRITTEN(window_create);
CIV3_HAND_WRITTEN(sprite_copy_surface);
CIV3_HAND_WRITTEN(pcx_read);
CIV3_HAND_WRITTEN(sprite_construct);
CIV3_HAND_WRITTEN(window_dismiss);
CIV3_HAND_WRITTEN(window_shown);
CIV3_HAND_WRITTEN(is_multiplayer);
CIV3_HAND_WRITTEN(text_reader_base_destruct);
CIV3_HAND_WRITTEN(text_reader_close);
CIV3_HAND_WRITTEN(text_reader_read_line);
CIV3_HAND_WRITTEN(text_reader_open);
CIV3_HAND_WRITTEN(text_reader_init);
CIV3_HAND_WRITTEN(text_reader_construct);
CIV3_HAND_WRITTEN(surface_destruct);
CIV3_HAND_WRITTEN(surface_construct);

namespace civ3::ui {

namespace {

using D = Demographics;
using PerPlayerF = std::array<float, 32>;
using PerPlayerI = std::array<int32_t, 32>;

constexpr uint32_t label_exit = 0x6f0;  // "Exit"
// A jgl surface's fill of a rectangle at an alpha.

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

int32_t me(rc::Cpu& c) { return civ3::the_main_screen(c).screen_player().get(); }

// Each city of the game, in the list's order.
template <class Fn> void each_city(rc::Cpu& c, Fn fn) {
	const IdList cities = the_city_list(c);
	for (int32_t id = 0; id <= cities.last(); ++id)
		if (const City city = cities.at_address<City>(cities.object(id))) fn(city);
}

// The others ranked with the screen's player: in the game, past the
// barbarians.
bool ranked(rc::Cpu& c, int32_t p) {
	const uint32_t id = u32(player(c, p).id());
	return (the_game(c).player_bits() & (1u << (id & 31))) && p != me(c) && id != 0;
}

// The rank: one more for each other for whom `better(p)` holds.
template <class Fn> int32_t rank_where(rc::Cpu& c, Fn better) {
	int32_t rank = 1;
	for (int32_t p = 0; p < 32; ++p)
		if (ranked(c, p) && better(p)) ++rank;
	return rank;
}

// Each tile that a player holds, with that player. Its territory is asked
// anew for each use, as the original asks it.
template <class Fn> void each_held_tile(rc::Cpu& c, Fn fn) {
	const Map map = the_map(c);
	for (int32_t i = 0; i < map.tile_count(); ++i) {
		const auto tile = [&] { return direct<map::tile>(c, map, i); };
		if (tile().get_territory(c)) fn(tile);
	}
}

int32_t territory(rc::Cpu& c, Tile tile) { return tile.get_territory(c); }

// Plain double compares: false for NaN, matching the original's fcom checks.
bool above(rc::Cpu&, double a, double b) { return a > b; }
bool below(rc::Cpu&, double a, double b) { return a < b; }

double at_most_99(rc::Cpu& c, float v) { return below(c, v, 99.0) ? static_cast<double>(v) : 99.0; }

// A building's part in literacy and life expectancy.
constexpr double a_third = 0x1.5555555555555p-2;

} // namespace

double demographics_approval(rc::Cpu& c, D, gaddr<int32_t> rank) {
	PerPlayerF rate{};
	PerPlayerI citizens{};
	each_city(c, [&](City city) {
		const int32_t size = city.population().size();
		citizens[city.owner()] += size;
		const int32_t idle = civ3::direct<civ3::cities::citizens_in_mood>(c,
			city, 2);
		const int32_t content = civ3::direct<civ3::cities::citizens_in_mood>(c,
			city, 0);
		float& r = rate[city.owner()];
		r = static_cast<float>(static_cast<double>(size - idle + content) + r);
	});
	const int32_t mine = me(c);
	const float own = static_cast<float>(static_cast<double>(rate[u32(mine)]) * 50.0 /
	                                     static_cast<double>(std::max(citizens[u32(mine)], 1)));
	deref(c, rank) = rank_where(c, [&](int32_t p) {
		return above(c, static_cast<double>(rate[u32(p)]) * 50.0 / static_cast<double>(citizens[u32(p)]), own);
	});
	return own;
}

double demographics_population(rc::Cpu& c, D, gaddr<int32_t> rank) {
	PerPlayerF people{};
	each_city(c, [&](City city) {
		const double size = static_cast<float>(city.population().size().get());
		const int32_t factor = static_cast<int32_t>(
		    static_cast<uint32_t>(civ3::direct<civ3::players::food_cost_factor>(c, player(c, city.owner()), false)));
		if (!factor) divide_error(c, "demographics_population");
		const int32_t stored = static_cast<int32_t>(u32(city.food()) * 10000u) / factor;
		float& v = people[city.owner()];
		v = static_cast<float>(static_cast<double>(stored) + (size + 1.0) * size * 0.5 * 10000.0 + v);
	});
	const float own = people[u32(me(c))];
	deref(c, rank) = rank_where(c, [&](int32_t p) { return above(c, people[u32(p)], own); });
	return own;
}

double demographics_gnp(rc::Cpu& c, D, gaddr<int32_t> rank) {
	PerPlayerF gnp{};
	for (int32_t p = 0; p < 32; ++p)
		if (the_game(c).player_bits() & (1u << (u32(player(c, p).id()) & 31)))
			gnp[u32(p)] = static_cast<float>(civ3::direct<civ3::players::gnp>(c,
				player(c, p)));
	const float own = gnp[u32(me(c))];
	deref(c, rank) = rank_where(c, [&](int32_t p) { return above(c, gnp[u32(p)], own); });
	return own;
}

double demographics_goods(rc::Cpu& c, D, gaddr<int32_t> rank) {
	PerPlayerF goods{};
	each_city(c, [&](City city) {
		float& v = goods[city.owner()];
		v = static_cast<float>(static_cast<double>(city.yields()[City::shields_net].get()) + v);
	});
	const float own = goods[u32(me(c))];
	deref(c, rank) = rank_where(c, [&](int32_t p) { return above(c, goods[u32(p)], own); });
	return own;
}

double demographics_land(rc::Cpu& c, D, gaddr<int32_t> rank) {
	PerPlayerI tiles{};
	each_held_tile(c, [&](auto tile) { ++tiles[u32(territory(c, tile()))]; });
	const int32_t own = tiles[u32(me(c))];
	deref(c, rank) = rank_where(c, [&](int32_t p) { return tiles[u32(p)] > own; });
	return static_cast<double>(static_cast<int32_t>(u32(own) * 100u));
}

double demographics_literacy(rc::Cpu& c, D, gaddr<int32_t> rank) {
	std::array<uint8_t, 32> has_university{}, checked{};
	PerPlayerI people{};
	PerPlayerF literate{};
	each_city(c, [&](City city) {
		const uint32_t owner = city.owner();
		const int32_t size = city.population().size();
		people[owner] += size;
		const auto buildings = civ3::the_scenario(c).buildings();
		for (int32_t b = 0; b < civ3::the_scenario(c).building_count().get(); ++b) {
			const biq::Building rec = buildings[u32(b)];
			if (!(rec.characteristics() & 0x20)) continue;
			if (direct<cities::has_improvement>(c, city, b, true) && !direct<cities::improvement_obsolete>(c, city, b)) {
				const double part = rec.characteristics() & 4 ? 1.0 : rec.characteristics() & 8 ? 0.5 : a_third;
				literate[owner] = static_cast<float>(static_cast<double>(size) * part + literate[owner]);
			}
			if (!checked[owner] && (rec.characteristics() & 4) &&
			    direct<players::has_tech>(c, player(c, owner), rec.required_tech())) {
				has_university[owner] = 1;
				checked[owner] = 1;
			}
		}
	});
	for (uint32_t p = 0; p < 32; ++p)
		if (has_university[p])
			literate[p] = static_cast<float>(static_cast<double>(people[p]) * 3.0 * 0.01 + literate[p]);
	const uint32_t mine = u32(me(c));
	const float rate = static_cast<float>(literate[mine] / static_cast<double>(std::max(people[mine], 1)));
	const float own = static_cast<float>(static_cast<double>(rate) * 100.0);
	deref(c, rank) = rank_where(c, [&](int32_t p) {
		return above(c, literate[u32(p)] / static_cast<double>(std::max(people[u32(p)], 1)) * 100.0, own);
	});
	return at_most_99(c, own);
}

double demographics_disease(rc::Cpu& c, D, gaddr<int32_t> rank) {
	PerPlayerI tiles{};
	PerPlayerF sick{};
	each_held_tile(c, [&](auto tile) {
		++tiles[u32(territory(c, tile()))];
		// The jungle's and the marsh's [guess].
		if (tile().terrain_type(c) == 8 || tile().terrain_type(c) == 4) {
			float& v = sick[u32(territory(c, tile()))];
			v = static_cast<float>(static_cast<double>(v) + 1.0);
		}
	});
	const auto share = [&](uint32_t p) {
		return static_cast<double>(sick[p]) * 100.0 / static_cast<double>(std::max(tiles[p], 1));
	};
	const float own = static_cast<float>(share(u32(me(c))));
	deref(c, rank) = rank_where(c, [&](int32_t p) { return below(c, share(u32(p)), own); });
	return own;
}

double demographics_pollution(rc::Cpu& c, D, gaddr<int32_t> rank) {
	PerPlayerF dirty{};
	each_held_tile(c, [&](auto tile) {
		if (!tile().has_pollution(c, 0)) return;
		float& v = dirty[u32(territory(c, tile()))];
		v = static_cast<float>(static_cast<double>(v) + 1.0);
	});
	const float own = dirty[u32(me(c))];
	deref(c, rank) = rank_where(c, [&](int32_t p) { return below(c, dirty[u32(p)], own); });
	return own;
}

double demographics_life_expectancy(rc::Cpu& c, D, gaddr<int32_t> rank) {
	PerPlayerF people{}, helped{};
	each_city(c, [&](City city) {
		const uint32_t owner = city.owner();
		const auto add = [&](float& v, double part) {
			v = static_cast<float>(static_cast<double>(city.population().size().get()) * part + v);
		};
		add(people[owner], 1.0);
		const auto buildings = civ3::the_scenario(c).buildings();
		for (int32_t b = 0; b < civ3::the_scenario(c).building_count().get(); ++b) {
			if (!direct<cities::has_improvement>(c, city, b, true) || direct<cities::improvement_obsolete>(c, city, b))
				continue;
			const biq::Building rec = buildings[u32(b)];
			if (rec.flags() & 0x200) add(helped[owner], a_third);
			if (rec.wonder_flags() & 0x200) add(helped[owner], 1.0);
			if (rec.flags() & 0x800) add(helped[owner], a_third);
			if (rec.flags() & 0x1000) add(helped[owner], a_third);
		}
	});
	const auto people_of = [&](uint32_t p) { return below(c, people[p], 1.0) ? 1.0 : static_cast<double>(people[p]); };
	const uint32_t mine = u32(me(c));
	const float own = static_cast<float>(helped[mine] / people_of(mine) * 80.0 + 20.0);
	deref(c, rank) = rank_where(c, [&](int32_t p) {
		return above(c, 80.0 / people_of(u32(p)) * helped[u32(p)] + 20.0, own);
	});
	return at_most_99(c, own);
}

double demographics_family_size(rc::Cpu& c, D, gaddr<int32_t> rank) {
	PerPlayerF children{};
	PerPlayerI cities{};
	each_city(c, [&](City city) {
		++cities[city.owner()];
		const double half = static_cast<double>(city.yields()[City::food_surplus].get()) * 0.5;
		float& v = children[city.owner()];
		v = static_cast<float>(v + (above(c, half, 1.0) ? half : 1.0));
	});
	const auto mean = [&](uint32_t p) { return static_cast<double>(children[p]) / static_cast<double>(cities[p]); };
	const float own = static_cast<float>(mean(u32(me(c))));
	deref(c, rank) = rank_where(c, [&](int32_t p) { return above(c, mean(u32(p)), own); });
	return own;
}

double demographics_military(rc::Cpu& c, D, gaddr<int32_t> rank) {
	PerPlayerF units{};
	PerPlayerI people{};
	for (int32_t p = 0; p < 32; ++p)
		if (the_game(c).player_bits() & (1u << (u32(player(c, p).id()) & 31)))
			units[u32(p)] = static_cast<float>(player(c, p).military_unit_count().get());
	each_city(c, [&](City city) { people[city.owner()] += city.population().size(); });
	const auto per_person = [&](uint32_t p) {
		return static_cast<double>(units[p]) * 10.0 / static_cast<double>(std::max(people[p], 1));
	};
	const float own = static_cast<float>(per_person(u32(me(c))));
	deref(c, rank) = rank_where(c, [&](int32_t p) { return above(c, per_person(u32(p)), own); });
	return own;
}

double demographics_income(rc::Cpu& c, D, gaddr<int32_t> rank) {
	PerPlayerF income{};
	PerPlayerI people{};
	each_city(c, [&](City city) {
		const uint32_t owner = city.owner();
		const int32_t size = city.population().size();
		const int32_t goods = civ3::the_scenario(c).resource_count();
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
	const float own = static_cast<float>(per_person(u32(me(c))));
	deref(c, rank) = rank_where(c, [&](int32_t p) { return above(c, per_person(u32(p)), own); });
	return own;
}

double demographics_productivity(rc::Cpu& c, D, gaddr<int32_t> rank) {
	PerPlayerI output{};
	each_city(c, [&](City city) {
		output[city.owner()] += city.yields()[City::commerce_net].get() + city.yields()[City::shields_net].get() +
		                        city.yields()[City::food_surplus].get();
	});
	const int32_t own = output[u32(me(c))];
	deref(c, rank) = rank_where(c, [&](int32_t p) { return output[u32(p)] > own; });
	return static_cast<double>(own);
}

void demographics_reckon(rc::Cpu& c, D self) {
	const auto reckon = [&](uint32_t k, auto statistic) {
		const gaddr<int32_t> rank = self.ranks()[k].ptr();
		self.values()[k] = static_cast<float>(statistic(rank));
	};
	reckon(0, [&](gaddr<int32_t> r) { return direct<demographics_approval>(c, self, gaddr<int32_t>(r)); });
	reckon(1, [&](gaddr<int32_t> r) { return direct<demographics_population>(c, self, gaddr<int32_t>(r)); });
	reckon(2, [&](gaddr<int32_t> r) { return direct<demographics_gnp>(c, self, gaddr<int32_t>(r)); });
	reckon(3, [&](gaddr<int32_t> r) { return direct<demographics_goods>(c, self, gaddr<int32_t>(r)); });
	reckon(4, [&](gaddr<int32_t> r) { return direct<demographics_land>(c, self, gaddr<int32_t>(r)); });
	reckon(5, [&](gaddr<int32_t> r) { return direct<demographics_literacy>(c, self, gaddr<int32_t>(r)); });
	reckon(6, [&](gaddr<int32_t> r) { return direct<demographics_disease>(c, self, gaddr<int32_t>(r)); });
	reckon(7, [&](gaddr<int32_t> r) { return direct<demographics_pollution>(c, self, gaddr<int32_t>(r)); });
	reckon(8, [&](gaddr<int32_t> r) { return direct<demographics_life_expectancy>(c, self, gaddr<int32_t>(r)); });
	reckon(9, [&](gaddr<int32_t> r) { return direct<demographics_family_size>(c, self, gaddr<int32_t>(r)); });
	reckon(10, [&](gaddr<int32_t> r) { return direct<demographics_military>(c, self, gaddr<int32_t>(r)); });
	reckon(11, [&](gaddr<int32_t> r) { return direct<demographics_income>(c, self, gaddr<int32_t>(r)); });
	reckon(12, [&](gaddr<int32_t> r) { return direct<demographics_productivity>(c, self, gaddr<int32_t>(r)); });
}

// The demographics' colours are RGB555's: the originals ask jgl's IsRGB565
// (slot 0xb4) for each, even for black, which answers 0
// (jgl/include/jgl/surface.h, SurfaceFormat).
void demographics_draw_statistics(rc::Cpu& c, D self) {
	const Surface surface = self.form().surface();
	const gaddr<char> temp = civ3::temp_str(c).ptr();
	const auto label = [&](uint32_t k) { return self.labels()[k].ptr(); };
	const auto style = [&](uint32_t color) { civ3::direct<civ3::engine::surface_set_style0>(c,
		surface, color, ~0u, 2, 2); };
	const auto plain_font = [&] { civ3::direct<civ3::engine::surface_set_font>(c, surface,
		civ3::ui::font_get_at(c, 0, 0xa, 0, 0), civ3::DrawingFont::none(c),
		civ3::DrawingFont::none(c), civ3::DrawingFont::none(c)); };
	const Bytes buffer(c, temp);
	const auto append = [&](gaddr<char> text) { buffer.strcat(Bytes(c, text)); };
	const auto append_space = [&] { buffer.strcat(" "); };
	const auto draw_temp = [&](uint32_t x, uint32_t y) {
		civ3::direct<civ3::engine::surface_draw_text_centered_at>(c, surface, temp, x, y,
			Bytes(c, temp).str().size());
	};
	constexpr uint32_t names_x = 0x26c, values_x = 0x31e, ranks_x = 0x39a;

	direct<demographics_reckon>(c, self);
	plain_font();
	civ3::temp_str(c).bytes()[0] = 0;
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
		civ3::temp_str(c).bytes()[0] = 0;
		append(label(D::statistics + k));
		draw_temp(names_x, y);
		if (self.ranks()[k] == -1) continue;
		civ3::temp_str(c).bytes()[0] = 0;
		if (rows[k].dollars) append(label(D::dollars));
		if (rows[k].space_after_dollars) append_space();
		crt::write_decimal(c, ((buffer + static_cast<uint32_t>(buffer.str().size())).ptr()).as<char>(), civ3::ftol(static_cast<double>(self.values()[k].get())));
		if (rows[k].unit) {
			append_space();
			append(label(rows[k].unit));
		}
		draw_temp(values_x, y);
		civ3::temp_str(c).bytes()[0] = 0;
		crt::write_decimal(c, temp.as<char>(), self.ranks()[k]);
		draw_temp(ranks_x, y);
	}
}

void demographics_draw_headings(rc::Cpu& c, D self) {
	const Surface surface = self.form().surface();
	const gaddr<char> temp = civ3::temp_str(c).ptr();
	const auto label = [&](uint32_t k) { return self.labels()[k].ptr(); };
	civ3::direct<civ3::engine::surface_set_font>(c, surface,
		civ3::ui::font_get_at(c, 0, 0x18, 0, 0), civ3::DrawingFont::none(c),
		civ3::DrawingFont::none(c), civ3::DrawingFont::none(c));
	civ3::direct<civ3::engine::surface_set_style0>(c, surface, 0x80000000u, ~0u, 2, 2);
	const auto heading = [&](gaddr<char> text, uint32_t x) {
		civ3::temp_str(c).bytes()[0] = 0;
		Bytes(c, temp).strcpy(Bytes(c, text));
		civ3::direct<civ3::engine::text_spread>(c, temp, 0x104, 0x20, 2);
		civ3::direct<civ3::engine::surface_draw_text>(c, surface, temp, x, 0x23,
			Bytes(c, temp).str().size());
	};
	heading(label(D::top_cities), 0x7a);
	heading(label(D::title), 0x240);
	const Button exit = self.exit();
	direct<button_create>(c, exit, gaddr<const char>(nullptr), 0, 0x3b8, 0x2ce, 0x48, 0x30, self.ptr(), 0u);
	for (uint32_t k = 0; k < 3; ++k) exit.images()[k] = civ3::advisor_close_sprites(c)[k];
	civ3::temp_str(c).bytes()[0] = 0;
	Bytes(c, temp).strcpy(Bytes(c, direct<engine::text_buffer_check_ptr>(c,
		the_text_buffer(c), text_labels(c)[label_exit / sizeof(uint32_t)].get())));
	direct<button_set_tooltip>(c, exit, gaddr<const char>(temp));
	exit.as<::civ3::Window>().refresh(c);
}

void demographics_draw_cities(rc::Cpu& c, D self) {
	// The rectangles the jgl surface fills and the text is drawn in, on the
	// stack; the calls go below them.
	constexpr uint32_t depth = 0x70;
	civ3::storage_t<Clip> rect_storage{};
	const Clip rect = civ3::local_view<Clip>(rect_storage);
	const Surface surface = self.form().surface();
	const gaddr<char> temp = civ3::temp_str(c).ptr();
	const LineRenderer gl = the_line_renderer(c);
	const auto style = [&](uint32_t color) { civ3::direct_at<civ3::engine::surface_set_style0>(c, depth,
		surface, color, ~0u, 2, 2); };
	const auto font = [&](uint32_t size) {
		civ3::direct_at<civ3::engine::surface_set_font>(c, depth, surface,
			civ3::ui::font_get_at(c, depth, size, 0, 0), civ3::DrawingFont::none(c),
			civ3::DrawingFont::none(c), civ3::DrawingFont::none(c));
	};
	const auto set_rect = [&](int32_t left, int32_t top, int32_t right, int32_t bottom) {
		rect.left() = left;
		rect.top() = top;
		rect.right() = right;
		rect.bottom() = bottom;
	};
	const auto fill_rect = [&](uint32_t color, uint32_t alpha) {
		if (const JglSurface s = *self.form().surface().jgl_surface())
			s.tint_at(c, depth, rect, static_cast<int32_t>(color), static_cast<int32_t>(alpha));
	};
	const auto text_in_rect = [&] {
		civ3::direct_at<civ3::engine::surface_draw_text_in_rect>(c, depth, surface, temp,
			rect, Bytes(c, temp).str().size());
	};
	const auto line = [&](int32_t x0, int32_t y0, int32_t x1, int32_t y1) {
		civ3::direct_at<civ3::engine::opengl_draw_line>(c, depth, gl, x0, y0, x1, y1);
	};
	const auto owner_color = [&](City city) { return civ3::direct_at<civ3::players::color>(c, depth,
		player(c, city.owner())); };
	civ3::direct_at<civ3::engine::opengl_set_opacity>(c, depth, gl, 0xff);
	civ3::direct_at<civ3::engine::opengl_set_color>(c, depth, gl, 0x80000000u);
	civ3::direct_at<civ3::engine::opengl_set_line_width>(c, depth, gl, 1);
	for (uint32_t k = 0; k < 5; ++k) {
		const int32_t y = 0xbc + static_cast<int32_t>(k) * 0x7a;
		const int32_t id = self.best_cities()[k];
		if (id == -1) continue;
		const City city(c, the_city_list(c).object(id).as<City>());
		civ3::direct_at<civ3::cities::draw_framed>(c, depth, city, surface, 0x89, y - 0x23, 0,
			1, 1, 1);
		civ3::temp_str(c).bytes()[0] = 0;
		font(0xa);
		Bytes(c, temp).strcpy(civ3::bytes_of(city.name()));
		const int32_t half = static_cast<int32_t>(civ3::direct_at<civ3::engine::surface_text_width>(c, depth,
			surface, temp)) / 2;
		const bool icon = static_cast<uint8_t>(civ3::direct_at<civ3::cities::has_hud_icon>(c, depth,
			city));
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
		civ3::temp_str(c).bytes()[0] = 0;
		crt::write_decimal(c, temp.as<char>(), city.population().size());
		text_in_rect();
		if (icon) {
			set_rect(name_right, y, half + 0xa5, bottom);
			fill_rect(owner_color(city), 0x19);
			civ3::direct_at<civ3::cities::draw_hud_icon>(c, depth, city, surface, half + 0x8f,
				y + 2);
		}
		// Its wonders, eight to a row.
		const auto buildings = civ3::the_scenario(c).buildings();
		int32_t wonders = 0;
		for (int32_t b = 0; b < civ3::the_scenario(c).building_count().get(); ++b) {
			if (!(buildings[u32(b)].characteristics() & 4) || !direct_at<cities::has_improvement>(c, depth, city, b, true))
				continue;
			const Civilopedia pedia = civ3::the_civilopedia(c);
			const int32_t entry = direct_at<civilopedia_link>(c, depth, pedia, b, CivilopediaEntry::great_wonder);
			pedia.entry(entry).draw_icon_at(c, depth, wonders % 8 * 0x21 + 0xe6, y - 0xbc + wonders / 8 * 0x21 + 0x64, self.form());
			++wonders;
		}
	}
}

void demographics_draw(rc::Cpu& c, D self) {
	const Surface surface = self.form().surface();
	civ3::direct<civ3::engine::opengl_init>(c, the_line_renderer(c),
		surface);
	civ3::direct<civ3::engine::sprite_draw>(c, civ3::Sprite(c, self.background()), surface, 0, 0,
		civ3::Palette::none(c));
	direct<demographics_draw_headings>(c, self);
	direct<demographics_draw_cities>(c, self);
	direct<demographics_draw_statistics>(c, self);
}

int32_t demographics_key(rc::Cpu& c, D self, int32_t, int32_t key) {
	const bool leave = key == 0xd || key == 0x1b;
	if (!leave && (key < 0x70 || key > 0x79)) return 1;
	if (leave) civ3::direct<civ3::game::play_sound_effect>(c, 0x15);
	if (self.background()) Sprite(c, self.background()).delete_with(c, 1);
	self.as<::civ3::Window>().end_modal(c);
	self.as<::civ3::Window>().close(c);
	civ3::direct<civ3::engine::form_reset>(c, self.as<civ3::Form>());
	if (!leave) self.key_after() = key;
	return 1;
}

void demographics_button(rc::Cpu& c, D self, int32_t id) {
	if (id) return;
	self.as<::civ3::Window>().end_modal(c);
	self.as<::civ3::Window>().close(c);
	civ3::direct<civ3::engine::form_reset>(c, self.as<civ3::Form>());
	if (self.background()) Sprite(c, self.background()).delete_with(c, 1);
}

void demographics_rank_cities(rc::Cpu& c, Demographics self) {
	const civ3::Array<civ3::Field<int32_t>, 5> best = self.best_cities();
	for (uint32_t k = 0; k < 5; ++k) best[k] = -1;
	const IdList cities = the_city_list(c);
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
			const City other(c, cities.object(best[k]).as<City>());
			if (culture(city) < culture(other) ||
			    (culture(city) == culture(other) && city.population().size() < other.population().size()))
				continue;
			for (uint32_t j = 4; j > k; --j) best[j] = best[j - 1].get();
			best[k] = id;
			break;
		}
	}
}

void demographics_show(rc::Cpu& c, Demographics self) {
	// The surface and the text reader, where the original's frame has them;
	// the calls go below its frame.
	constexpr uint32_t depth = 0x4ec;

	civ3::storage_t<Surface> surface_storage{};
	const Surface surface = civ3::local_view<Surface>(surface_storage);
	civ3::storage_t<TextReader> reader_storage{};
	const TextReader reader = civ3::local_view<TextReader>(reader_storage);
	civ3::direct_at<civ3::engine::surface_construct>(c, depth, surface);
	civ3::direct_at<civ3::engine::text_reader_construct>(c, depth, reader);
	if (civ3::direct_at<civ3::net::is_multiplayer>(c, depth) &&
	    civ3::direct_at<civ3::engine::window_shown>(c, depth, civ3::the_right_click_menu(c).form().window()))
		civ3::direct_at<civ3::ui::window_dismiss>(c, depth, civ3::the_right_click_menu(c).form().window());
	civ3::direct_at<civ3::engine::text_reader_init>(c, depth, reader, 0x104);
	const auto resolve = [&](gaddr<const char> name) {
		return direct_at<paths::scenario_resolve>(c, depth, civ3::the_scenario(c), gaddr<const char>(name), true);
	};
	if (!civ3::direct_at<civ3::engine::text_reader_open>(c, depth, reader,
		resolve(::civ3::image_strings::labels_file(c).get()), ::source_literals::str_demo_win.ptr())) {
		for (uint32_t k = 0; k < 25; ++k) {
			const gaddr<char> line = civ3::direct_at<civ3::engine::text_reader_read_line>(c, depth + 0xc,
				reader);
			platform::cp1252::copy_bounded(civ3::host_buffer(c, self.labels()[k].ptr()), civ3::host_text(c, line), 0x104);
		}
	}
	civ3::direct_at<civ3::engine::text_reader_close>(c, depth, reader);
	const gaddr<void> block = direct_at<crt::operator_new>(c, depth, Sprite::size);
	self.background() = block ? civ3::direct_at<civ3::engine::sprite_construct>(c, depth, Sprite(c, block.as<Sprite>())).ptr()
	                          : nullptr;
	self.key_after() = 0;
	civ3::direct_at<civ3::game::play_sound_effect>(c, depth, 0x15);
	civ3::direct_at<civ3::engine::pcx_read>(c, depth, surface,
		resolve(::source_literals::str_art_demographics.ptr()), civ3::Palette::none(c), 0, 0x100, 1);
	civ3::direct_at<civ3::engine::sprite_copy_surface>(c, depth, civ3::Sprite(c, self.background()),
		surface, 0, 0, 0x400, 0x300, 1, 1);
	const auto centred = [](int32_t screen, int32_t size) { return (screen - size) / 2; };
	civ3::direct_at<civ3::engine::window_create>(c, depth, self.as<civ3::Form>(),
		centred(civ3::the_scenario(c).screen_width(), 0x400),
		centred(civ3::the_scenario(c).screen_height(), 0x300), 0x400, 0x300, civ3::gaddr<const char>(nullptr), 0x20,
		civ3::the_main_screen(c).as<civ3::Window>(), civ3::Window::none(c), civ3::engine::WindowFrameMetrics::none(c));
	direct_at<demographics_rank_cities>(c, depth, self);
	direct_at<window_open>(c, depth, self.as<Window>(), 0u);
	civ3::direct_at<civ3::ui::close_popups>(c, depth, false);
	self.as<::civ3::Window>().run_at(c, depth, 0, 0, 0);
	if (const int32_t key = self.key_after()) {
		const uint32_t window = civ3::engine::window_graphics(c)->window_handle_at(c, depth);
		civ3::platform_at<platform::timer::post>(c, depth, window, 0x100, u32(key), 0);
		self.key_after() = 0;
	}
	reader.vtable() = CIV3_VTABLE(text_reader_vtable);
	civ3::direct_at<civ3::engine::text_reader_base_destruct>(c, depth, reader);
	civ3::direct_at<civ3::engine::surface_destruct>(c, depth, surface);
}

// Its form and its button (0x1f5c), and its vtables.
Demographics demographics_construct(rc::Cpu& c, Demographics self) {
	civ3::direct<civ3::engine::form_construct>(c, self.as<civ3::Form>());
	construct_button(c, self.exit());
	set_form_vtables(self.as<civ3::Form>(), CIV3_VTABLE(demographics_vtable), CIV3_VTABLE(demographics_part_vtable));
	return self;
}
void demographics_destruct(rc::Cpu& c, Demographics self) {
	set_form_vtables(self.as<civ3::Form>(), CIV3_VTABLE(demographics_vtable), CIV3_VTABLE(demographics_part_vtable));
	destruct_button_inline(c, self.exit());
	civ3::direct<civ3::engine::form_destruct>(c, self.as<civ3::Form>());
}

D demographics_delete(rc::Cpu& c, D self, uint32_t flags) {
	direct<demographics_destruct>(c, self);
	if (flags & 1) direct<crt::operator_delete>(c, self.ptr());
	return self;
}

D demographics_surface_delete(rc::Cpu& c, Surface surface, uint32_t flags) {
	return direct<demographics_delete>(c, Form::from_surface(surface).as<D>(), flags);
}

} // namespace civ3::ui

CIV3_ADAPTER(demographics_approval, civ3::ui::demographics_approval);
CIV3_ADAPTER(demographics_population, civ3::ui::demographics_population);
CIV3_ADAPTER(demographics_gnp, civ3::ui::demographics_gnp);
CIV3_ADAPTER(demographics_goods, civ3::ui::demographics_goods);
CIV3_ADAPTER(demographics_land, civ3::ui::demographics_land);
CIV3_ADAPTER(demographics_literacy, civ3::ui::demographics_literacy);
CIV3_ADAPTER(demographics_disease, civ3::ui::demographics_disease);
CIV3_ADAPTER(demographics_pollution, civ3::ui::demographics_pollution);
CIV3_ADAPTER(demographics_life_expectancy, civ3::ui::demographics_life_expectancy);
CIV3_ADAPTER(demographics_family_size, civ3::ui::demographics_family_size);
CIV3_ADAPTER(demographics_military, civ3::ui::demographics_military);
CIV3_ADAPTER(demographics_income, civ3::ui::demographics_income);
CIV3_ADAPTER(demographics_productivity, civ3::ui::demographics_productivity);
CIV3_ADAPTER(demographics_reckon, civ3::ui::demographics_reckon);
CIV3_ADAPTER(demographics_draw, civ3::ui::demographics_draw);
CIV3_ADAPTER(demographics_draw_headings, civ3::ui::demographics_draw_headings);
CIV3_ADAPTER(demographics_draw_cities, civ3::ui::demographics_draw_cities);
CIV3_ADAPTER(demographics_draw_statistics, civ3::ui::demographics_draw_statistics);
CIV3_ADAPTER(demographics_key, civ3::ui::demographics_key);
CIV3_ADAPTER(demographics_button, civ3::ui::demographics_button);
CIV3_ADAPTER(demographics_construct, civ3::ui::demographics_construct);
CIV3_ADAPTER(demographics_destruct, civ3::ui::demographics_destruct);
CIV3_ADAPTER(demographics_rank_cities, civ3::ui::demographics_rank_cities);
CIV3_ADAPTER(demographics_show, civ3::ui::demographics_show);
CIV3_ADAPTER(demographics_delete, civ3::ui::demographics_delete);
CIV3_ADAPTER(demographics_surface_delete, civ3::ui::demographics_surface_delete);
