// The Campaigns screen (civ3/include/civ3/game/hall_of_fame.h's
// CampaignScreen): its constructor, its show and run, its paint and its
// table of the campaigns' record, the search for the next campaign's file,
// and its buttons.
//
// The paint's title rectangle, the table's score text and the search's
// scenario screen are where the original's frames have them: their
// addresses go to the callees.

#include "civ3/crt/runtime.h"
#include "civ3/ui/game_popup.h"
#include "civ3/crt/strings.h"
#include "civ3/game/biq/civilization.h"
#include "civ3/game/biq/difficulty.h"
#include "civ3/game/hall_of_fame.h"
#include "civ3/game/scenario_list.h"
#include "civ3/guest/override.h"

#include <cstring>

CIV3_HAND_WRITTEN(form_construct);
CIV3_HAND_WRITTEN(form_destruct);
CIV3_HAND_WRITTEN(sprite_release);
CIV3_HAND_WRITTEN(sprite_construct);
CIV3_HAND_WRITTEN(window_open);
CIV3_HAND_WRITTEN(close_popups);
CIV3_HAND_WRITTEN(opengl_init);
CIV3_HAND_WRITTEN(opengl_set_opacity);
CIV3_HAND_WRITTEN(opengl_set_line_width);
CIV3_HAND_WRITTEN(opengl_set_color);
CIV3_HAND_WRITTEN(opengl_draw_line);
CIV3_HAND_WRITTEN(form_clear);
CIV3_HAND_WRITTEN(sprite_draw);
CIV3_HAND_WRITTEN(font_get);
CIV3_HAND_WRITTEN(surface_set_font);
CIV3_HAND_WRITTEN(surface_set_style0);
CIV3_HAND_WRITTEN(surface_draw_text_at);
CIV3_HAND_WRITTEN(surface_draw_text_in_rect);
CIV3_HAND_WRITTEN(text_spread);
CIV3_HAND_WRITTEN(window_move);
CIV3_HAND_WRITTEN(play_sound_effect);
CIV3_HAND_WRITTEN(form_reset);
CIV3_HAND_WRITTEN(scenario_screen_construct);
CIV3_HAND_WRITTEN(scenario_screen_destruct);

namespace {

namespace globals = civ3::globals;
using civ3::CampaignEntry;
using civ3::CampaignRecord;
using civ3::CampaignScreen;
using civ3::HallOfFame;
using civ3::gaddr;
using rc::Cpu;

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
int32_t screen_width(const Cpu& c) { return static_cast<int32_t>(rc::rd32(c.mem, globals::screen_width)); }
int32_t screen_height(const Cpu& c) { return static_cast<int32_t>(rc::rd32(c.mem, globals::screen_height)); }

// The labels of #CAMPAIGN_RECORD (campaign_labels, lines of 0x104): the
// title, the table's heads (the scenario, the score, the civilization and
// the difficulty) and an unplayed campaign's score.
constexpr uint32_t label_size = 0x104;
constexpr uint32_t title_label = 0, scenario_label = 3, score_label = 6, civilization_label = 4, difficulty_label = 5,
                   unplayed_label = 7;
uint32_t label(uint32_t k) { return globals::campaign_labels + k * label_size; }

// The table's columns past its left (the background's, + 0xc4), and its
// rows' step.
constexpr int32_t score_column = 0xd8, civilization_column = 0x14a, difficulty_column = 0x1fe, row_step = 0x18;
// The screen's buttons' ids (campaign_screen_init's): Exit, the Hall of
// Fame, Next.
constexpr int32_t exit_id = 2, hall_of_fame_id = 3, next_id = 4;
// The keys that close it: Escape (with the sound of a cancel) and Return.
constexpr int32_t key_escape = 0x1b, key_return = 0xd;

// The originals' inline strcpy of `src` to `to`, and into the screens'
// temp_str.
void copy(Cpu& c, uint32_t to, uint32_t src) {
	for (;; ++src, ++to) {
		const uint8_t b = rc::rd8(c.mem, src);
		rc::wr8(c.mem, to, b);
		if (!b) break;
	}
}
void to_temp(Cpu& c, uint32_t src) { copy(c, globals::temp_str, src); }
uint32_t temp_length(const Cpu& c) { return static_cast<uint32_t>(std::strlen(civ3::ptr(c, globals::temp_str))); }

// The text of `src` drawn in the font at (x, y) of the surface, by way of
// temp_str.
void draw_text(Cpu& c, uint32_t depth, uint32_t surface, uint32_t font, uint32_t src, int32_t x, int32_t y) {
	to_temp(c, src);
	civ3::method_at(c, depth, civ3_surface_draw_text_at, surface, {font, globals::temp_str, u32(x), u32(y), temp_length(c)});
}

// The style of the table's black text, its outline -1, as each draw sets it.
// The screen's colours are RGB555's: the originals ask jgl's IsRGB565 (slot
// 0xb4) for each, even black, which answers 0 (jgl/include/jgl/surface.h,
// SurfaceFormat).
void black_text(Cpu& c, uint32_t depth, uint32_t surface, uint32_t color = 0x80000000u) {
	civ3::method_at(c, depth, civ3_surface_set_style0, surface, {color, 0xffffffffu, 2, 2});
}

// The renderer's line set up for the table's rules: half opaque, of 6, black.
void rule_style(Cpu& c, uint32_t depth) {
	civ3::method_at(c, depth, civ3_opengl_set_opacity, globals::opengl_renderer, {0x80});
	civ3::method_at(c, depth, civ3_opengl_set_line_width, globals::opengl_renderer, {6});
}

} // namespace

namespace civ3::hall_of_fame {

CampaignScreen screen_construct(Cpu& c, CampaignScreen self) {
	constexpr uint32_t depth = 0x14;
	method_at(c, depth, civ3_form_construct, self.addr);
	method_at(c, depth, civ3_sprite_construct, self.addr + 0x574);
	direct_at<ui::button_construct>(c, depth, Button(c, self.exit_button().addr));
	direct_at<ui::button_construct>(c, depth, Button(c, self.hall_of_fame_button().addr));
	direct_at<crt::eh_vector_constructor_iterator>(c, depth, gaddr<void>(self.next_images().addr), Sprite::size, 3,
	                                               entries::sprite_construct, entries::sprite_destruct);
	direct_at<ui::button_construct>(c, depth, Button(c, self.next_button().addr));
	const Form form(c, self.addr);
	form.window().vtable() = globals::campaign_screen_vtable;
	form.surface().vtable() = globals::campaign_screen_part_vtable;
	return self;
}

// Its destructor at the exit: its vtables, then its members from the last,
// the buttons' destructors inlined.
void screen_destruct(Cpu& c, CampaignScreen self) {
	const Form form(c, self.addr);
	form.window().vtable() = globals::campaign_screen_vtable;
	form.surface().vtable() = globals::campaign_screen_part_vtable;
	ui::destruct_popup_button<ui::Inline::once>(c, 0, Button(c, self.next_button().addr));
	direct<crt::eh_vector_destructor_iterator>(c, gaddr<void>(self.next_images().addr), Sprite::size, 3,
	                                           entries::sprite_destruct);
	ui::destruct_popup_button<ui::Inline::once>(c, 0, Button(c, self.hall_of_fame_button().addr));
	ui::destruct_popup_button<ui::Inline::once>(c, 0, Button(c, self.exit_button().addr));
	rc::wr32(c.mem, self.addr + 0x574, globals::sprite_vtable);
	call_method(c, civ3_sprite_release, self.addr + 0x574);
	call_method(c, civ3_form_destruct, self.addr);
}

int32_t screen_show(Cpu& c, CampaignScreen self, uint8_t show_next) {
	constexpr uint32_t depth = 4;
	self.result() = 0;
	if (direct_at<screen_init>(c, depth, self, show_next)) {
		method_at(c, depth, civ3_window_open, self.addr, {0});
		call_at(c, depth, civ3_close_popups, {0});
		virtual_at(c, depth, self.addr, Window::run_slot, {0, 0, 0});
	}
	return self.result();
}

// The background centred on the screen, the title in its box (spread as
// the labels' texts are), the table, and the buttons redrawn: the Hall of
// Fame's where it shows, and Exit.
void screen_paint(Cpu& c, CampaignScreen self) {
	constexpr uint32_t depth = 0x20;
	const uint32_t surface = self.addr + Form::surface_at, rect = c.esp - 0x10;
	const int32_t x = (screen_width(c) - self.width()) / 2, y = (screen_height(c) - self.height()) / 2;
	method_at(c, depth, civ3_opengl_init, globals::opengl_renderer, {surface});
	method_at(c, depth, civ3_form_clear, self.addr, {0x80000000u});
	method_at(c, depth, civ3_sprite_draw, self.addr + 0x574, {surface, u32(x), u32(y), 0});
	method_at(c, depth, civ3_surface_set_font, surface, {call_at(c, depth, civ3_font_get, {0x18, 0, 0}), 0, 0, 0});
	black_text(c, depth, surface);
	to_temp(c, label(title_label));
	const uint32_t box[] = {0xf7, 0x1a, 0x309, 0x34};
	for (uint32_t k = 0; k < 4; ++k) rc::wr32(c.mem, rect + 4 * k, box[k]);
	call_at(c, depth, civ3_text_spread, {globals::temp_str, 0x104, 0x20, 2});
	method_at(c, depth, civ3_surface_draw_text_in_rect, surface, {globals::temp_str, rect, temp_length(c)});
	direct_at<screen_draw_table>(c, depth, self);
	if (self.show_next()) virtual_at(c, depth, self.hall_of_fame_button().addr, 0x124);
	virtual_at(c, depth, self.exit_button().addr, 0x124);
}

// The table: its heads in a font of 18 and two rules under them, then a row
// in a font of 12 for each entry of the record in use: a won campaign's
// name, score (weighed by its difficulty), civilization and difficulty
// (their names kept in the entry the first time); an unplayed one's name
// and the unplayed label, in grey, the first of them that has its next file
// with the Next button shown by it.
void screen_draw_table(Cpu& c, CampaignScreen self) {
	constexpr uint32_t depth = 0x7c;
	const uint32_t surface = self.addr + Form::surface_at, digits = c.esp - 0x50;
	const uint32_t heads = call_at(c, depth, civ3_font_get, {0x12, 0, 0});
	method_at(c, depth, civ3_surface_set_font, surface, {heads, 0, 0, 0});
	black_text(c, depth, surface);
	const int32_t left = (screen_width(c) - self.width()) / 2 + 0xc4;
	const int32_t top = (screen_height(c) - self.height()) / 2 + 0x64;
	draw_text(c, depth, surface, heads, label(scenario_label), left, top + 0x19);
	draw_text(c, depth, surface, heads, label(score_label), left + score_column, top + 0x19);
	draw_text(c, depth, surface, heads, label(civilization_label), left + civilization_column, top + 0x19);
	draw_text(c, depth, surface, heads, label(difficulty_label), left + difficulty_column, top + 0x19);
	rule_style(c, depth);
	method_at(c, depth, civ3_opengl_set_color, globals::opengl_renderer, {0x80000000u});
	for (const int32_t below : {0x31, 0x34}) {
		const uint32_t y = u32(top + below);
		method_at(c, depth, civ3_opengl_draw_line, globals::opengl_renderer, {u32(left - 0x14), y, u32(left + 0x26c), y});
	}
	const uint32_t rows = call_at(c, depth, civ3_font_get, {0xc, 0, 0});
	method_at(c, depth, civ3_surface_set_font, surface, {rows, 0, 0, 0});
	const CampaignRecord record = the_campaign_record(c);
	bool next_shown = false;
	int32_t y = top + 0x49;
	for (int32_t k = 0; k < record.count(); ++k, y += row_step) {
		const CampaignEntry e = record.entry(k);
		rule_style(c, depth);
		black_text(c, depth, surface);
		if (direct_at<score>(c, depth, int32_t{e.score()}, int32_t{e.difficulty()}) > 0) {
			draw_text(c, depth, surface, rows, e.name().addr, left, y);
			crt::write_decimal(c, digits, direct_at<score>(c, depth, int32_t{e.score()}, int32_t{e.difficulty()}));
			rc::wr8(c.mem, globals::temp_str, 0);
			draw_text(c, depth, surface, rows, digits, left + score_column, y);
			if (!rc::rd8(c.mem, e.civilization_name().addr)) {
				const biq::Civilization civ = Ptr<biq::Civilization>(c.mem, globals::scenario_civilizations)[u32(e.civilization())];
				copy(c, e.civilization_name().addr, virtual_at(c, depth, civ.addr, biq::Civilization::get_noun_slot));
			}
			draw_text(c, depth, surface, rows, e.civilization_name().addr, left + civilization_column, y);
			if (!rc::rd8(c.mem, e.difficulty_name().addr)) {
				const biq::Difficulty level = Ptr<biq::Difficulty>(c.mem, globals::scenario_difficulties)[u32(e.difficulty())];
				copy(c, e.difficulty_name().addr, level.name().addr);
			}
			draw_text(c, depth, surface, rows, e.difficulty_name().addr, left + difficulty_column, y);
		} else {
			if (!next_shown && direct_at<screen_find_next>(c, depth, self, gaddr<const char>(e.name().addr))) {
				const Button next(c, self.next_button().addr);
				method_at(c, depth, civ3_window_move, next.addr, {u32(left + difficulty_column), u32(y - 0xb)});
				virtual_at(c, depth, next.addr, Window::open_slot, {0});
				next_shown = true;
			}
			draw_text(c, depth, surface, rows, e.name().addr, left, y);
			method_at(c, depth, civ3_surface_set_style0, surface, {0x80004210u, 0xffffffffu, 2, 2});
			draw_text(c, depth, surface, rows, label(unplayed_label), left + score_column, y);
		}
	}
}

// The first file of Conquests!' folder for the campaign `name`, its path
// into the screen's next_path, found with a scenario screen on the frame
// (of Conquests!' folder).
bool screen_find_next(Cpu& c, CampaignScreen self, gaddr<const char> name) {
	constexpr uint32_t depth = 0x291c;
	const ScenarioScreen screen(c, c.esp - 0x2918);
	method_at(c, depth, civ3_scenario_screen_construct, screen.addr, {0});
	const bool found = direct_at<scenario_list::find>(c, depth, screen, name);
	if (found) copy(c, self.next_path().addr, screen.path().addr);
	method_at(c, depth, civ3_scenario_screen_destruct, screen.addr);
	return found;
}

// A button (its vtable's slot 0xd4): each plays the click and closes the
// screen; the Hall of Fame's shows it then, and Next's makes the show's
// result 1.
void screen_button(Cpu& c, CampaignScreen self, int32_t id) {
	constexpr uint32_t depth = 4;
	if (id != exit_id && id != hall_of_fame_id && id != next_id) return;
	call_at(c, depth, civ3_play_sound_effect, {0});
	virtual_at(c, depth, self.addr, Window::close_slot);
	if (id == hall_of_fame_id) direct_at<hall_show>(c, depth, HallOfFame(c, globals::hall_of_fame));
	else if (id == next_id) self.result() = 1;
}

uint32_t screen_key_down(Cpu& c, Form self, int32_t, int32_t key) {
	constexpr uint32_t depth = 0;
	if (key == key_escape) call_at(c, depth, civ3_play_sound_effect, {1});
	else if (key == key_return) call_at(c, depth, civ3_play_sound_effect, {0});
	else return 1;
	virtual_at(c, depth, self.addr, Window::end_modal_slot);
	virtual_at(c, depth, self.addr, Window::close_slot);
	method_at(c, depth, civ3_form_reset, self.addr);
	return 1;
}

} // namespace civ3::hall_of_fame

// A child list box's row chosen (its vtable's slot 0x10c, which only
// list_box_chosen calls, on the box's parent): Exit's button. The screen
// has no list box, so nothing calls it.
CIV3_THISCALL(campaign_screen_list_chosen, 1) { return civ3::call_virtual(c, c.ecx, 0xd4, {2}); }

CIV3_ADAPTER(campaign_screen_construct, civ3::hall_of_fame::screen_construct);
CIV3_ADAPTER(campaign_screen_destruct, civ3::hall_of_fame::screen_destruct);
CIV3_ADAPTER(campaign_screen_show, civ3::hall_of_fame::screen_show);
CIV3_ADAPTER(campaign_screen_paint, civ3::hall_of_fame::screen_paint);
CIV3_ADAPTER(campaign_screen_draw_table, civ3::hall_of_fame::screen_draw_table);
CIV3_ADAPTER(campaign_screen_find_next, civ3::hall_of_fame::screen_find_next);
CIV3_ADAPTER(campaign_screen_button, civ3::hall_of_fame::screen_button);
CIV3_ADAPTER(campaign_screen_key_down, civ3::hall_of_fame::screen_key_down);
