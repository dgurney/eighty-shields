// The Campaigns screen (civ3/include/civ3/game/hall_of_fame.h's
// CampaignScreen): its constructor, its show and run, its paint and its
// table of the campaigns' record, the search for the next campaign's file,
// and its buttons.
//
// The paint's title rectangle, the table's score text and the search's
// scenario screen are where the original's frames have them: their
// addresses go to the callees.

#include "civ3/crt/runtime.h"
#include "civ3/crt/strings.h"
#include "civ3/engine/files.h"
#include "civ3/engine/native/drawing.h"
#include "civ3/engine/native/form.h"
#include "civ3/engine/native/form_fill.h"
#include "civ3/engine/native/lines.h"
#include "civ3/engine/native/sprites.h"
#include "civ3/engine/native/text_alignment.h"
#include "civ3/engine/native/text_flow.h"
#include "civ3/engine/native/text_helpers.h"
#include "civ3/engine/native/window_manager.h"
#include "civ3/game/audio.h"
#include "civ3/game/biq/civilization.h"
#include "civ3/game/biq/difficulty.h"
#include "civ3/game/hall_of_fame.h"
#include "civ3/game/scenario.h"
#include "civ3/game/scenario_list.h"
#include "civ3/guest/bytes.h"
#include "civ3/ui/game_popup.h"
#include "civ3/ui/native/scenario_screen.h"
#include "civ3/ui/native/ui_styles.h"

namespace {

namespace engine = civ3::engine;
using civ3::Bytes;
using civ3::CampaignEntry;
using civ3::CampaignRecord;
using civ3::CampaignScreen;
using civ3::DrawingFont;
using civ3::HallOfFame;
using civ3::Surface;
using civ3::direct_at;
using civ3::gaddr;
using rc::Cpu;

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
int32_t screen_width(const Cpu& c) { return static_cast<int32_t>(civ3::the_scenario(c).screen_width().get()); }
int32_t screen_height(const Cpu& c) { return static_cast<int32_t>(civ3::the_scenario(c).screen_height().get()); }

// The labels of #CAMPAIGN_RECORD (campaign_labels, lines of 0x104): the
// title, the table's heads (the scenario, the score, the civilization and
// the difficulty) and an unplayed campaign's score.
constexpr uint32_t label_size = 0x104;
constexpr uint32_t title_label = 0, scenario_label = 3, score_label = 6, civilization_label = 4, difficulty_label = 5,
                   unplayed_label = 7;
CIV3_GLOBAL(campaign_labels, campaign_labels, char[19][label_size]);
CIV3_GLOBAL(the_hall_of_fame, hall_of_fame, HallOfFame);

gaddr<const char> label(const Cpu& c, uint32_t k) { return campaign_labels(c)[k].ptr(); }

// The table's columns past its left (the background's, + 0xc4), and its
// rows' step.
constexpr int32_t score_column = 0xd8, civilization_column = 0x14a, difficulty_column = 0x1fe, row_step = 0x18;
// The screen's buttons' ids (campaign_screen_init's): Exit, the Hall of
// Fame, Next.
constexpr int32_t exit_id = 2, hall_of_fame_id = 3, next_id = 4;
// The keys that close it: Escape (with the sound of a cancel) and Return.
constexpr int32_t key_escape = 0x1b, key_return = 0xd;

void to_temp(Cpu& c, gaddr<const char> src) { civ3::bytes_of(civ3::temp_str(c)).strcpy(Bytes(c, src)); }
int32_t temp_length(const Cpu& c) {
	return static_cast<int32_t>(civ3::bytes_of(civ3::temp_str(c)).str().size());
}

// The text of src is drawn by way of temp_str.
void draw_text(Cpu& c, uint32_t depth, Surface surface, DrawingFont font, gaddr<const char> src, int32_t x, int32_t y) {
	to_temp(c, src);
	direct_at<engine::surface_draw_text_at>(c, depth, surface, font, civ3::temp_str(c).ptr().as<const char>(),
	                                         u32(x), u32(y), temp_length(c));
}

void set_font(Cpu& c, uint32_t depth, Surface surface, DrawingFont font) {
	const DrawingFont none(c, 0);
	direct_at<engine::surface_set_font>(c, depth, surface, font, none, none, none);
}

// The screen's colours are RGB555's: the originals ask jgl's IsRGB565 (slot
// 0xb4) for each, even black, which answers 0 (jgl/include/jgl/surface.h,
// SurfaceFormat).
void table_text_style(Cpu& c, uint32_t depth, Surface surface, uint32_t color) {
	direct_at<engine::surface_set_style0>(c, depth, surface, color, 0xffffffffu, 2, 2);
}

// The renderer's line set up for the table's rules: half opaque, of 6, black.
void rule_style(Cpu& c, uint32_t depth) {
	const civ3::LineRenderer line = civ3::the_line_renderer(c);
	direct_at<engine::opengl_set_opacity>(c, depth, line, uint8_t{0x80});
	direct_at<engine::opengl_set_line_width>(c, depth, line, 6);
}

} // namespace

namespace civ3::hall_of_fame {

CampaignScreen screen_construct(Cpu& c, CampaignScreen self) {
	constexpr uint32_t depth = 0x14;
	direct_at<engine::form_construct>(c, depth, self.form());
	direct_at<engine::sprite_construct>(c, depth, self.background());
	direct_at<ui::button_construct>(c, depth, self.exit_button());
	direct_at<ui::button_construct>(c, depth, self.hall_of_fame_button());
	direct_at<crt::eh_vector_constructor_iterator>(c, depth, self.next_images().ptr(), Sprite::size, 3,
	                                               code_of<&engine::sprite_construct>(), code_of<&engine::sprite_destruct>());
	direct_at<ui::button_construct>(c, depth, self.next_button());
	const Form form = self.form();
	form.window().vtable() = CIV3_VTABLE(campaign_screen_vtable);
	form.surface().vtable() = CIV3_VTABLE(campaign_screen_part_vtable);
	return self;
}

// Its destructor at the exit: its vtables, then its members from the last,
// the buttons' destructors inlined.
void screen_destruct(Cpu& c, CampaignScreen self) {
	const Form form = self.form();
	form.window().vtable() = CIV3_VTABLE(campaign_screen_vtable);
	form.surface().vtable() = CIV3_VTABLE(campaign_screen_part_vtable);
	ui::destruct_popup_button<ui::Inline::once>(c, 0, self.next_button());
	direct<crt::eh_vector_destructor_iterator>(c, self.next_images().ptr(), Sprite::size, 3,
	                                           code_of<&engine::sprite_destruct>());
	ui::destruct_popup_button<ui::Inline::once>(c, 0, self.hall_of_fame_button());
	ui::destruct_popup_button<ui::Inline::once>(c, 0, self.exit_button());
	self.background().vtable() = CIV3_VTABLE(sprite_vtable);
	direct<engine::sprite_release>(c, self.background());
	direct<engine::form_destruct>(c, form);
}

int32_t screen_show(Cpu& c, CampaignScreen self, uint8_t show_next) {
	constexpr uint32_t depth = 4;
	self.result() = 0;
	if (direct_at<screen_init>(c, depth, self, show_next)) {
		civ3::direct_at<civ3::ui::window_open>(c, depth, self.form().window(), 0);
		direct_at<ui::close_popups>(c, depth, false);
		self.form().window().run_at(c, depth, 0, 0, 0);
	}
	return self.result();
}

// The background centred on the screen, the title in its box (spread as
// the labels' texts are), the table, and the buttons redrawn: the Hall of
// Fame's where it shows, and Exit.
void screen_paint(Cpu& c, CampaignScreen self) {
	constexpr uint32_t depth = 0x20;
	const Surface surface = self.form().surface();
	civ3::storage_t<Clip> rect_storage{};
	const Clip rect = civ3::local_view<Clip>(rect_storage);
	const int32_t x = (screen_width(c) - self.width()) / 2, y = (screen_height(c) - self.height()) / 2;
	direct_at<engine::opengl_init>(c, depth, the_line_renderer(c), surface);
	direct_at<engine::form_clear>(c, depth, self.form(), 0x80000000u);
	direct_at<engine::sprite_draw>(c, depth, self.background(), surface, u32(x), u32(y), Palette::none(c));
	set_font(c, depth, surface, ui::font_get_at(c, depth, 0x18, 0, 0));
	table_text_style(c, depth, surface, 0x80000000u);
	to_temp(c, label(c, title_label));
	rect.left() = 0xf7;
	rect.top() = 0x1a;
	rect.right() = 0x309;
	rect.bottom() = 0x34;
	direct_at<engine::text_spread>(c, depth, temp_str(c).ptr().as<char>(), label_size, uint8_t{0x20}, 2u);
	direct_at<engine::surface_draw_text_in_rect>(c, depth, surface, temp_str(c).ptr().as<const char>(), rect, temp_length(c));
	direct_at<screen_draw_table>(c, depth, self);
	if (self.show_next()) self.hall_of_fame_button().control().form().window().refresh_at(c, depth);
	self.exit_button().control().form().window().refresh_at(c, depth);
}

// The table: its heads in a font of 18 and two rules under them, then a row
// in a font of 12 for each entry of the record in use: a won campaign's
// name, score (weighed by its difficulty), civilization and difficulty
// (their names kept in the entry the first time); an unplayed one's name
// and the unplayed label, in grey, the first of them that has its next file
// with the Next button shown by it.
void screen_draw_table(Cpu& c, CampaignScreen self) {
	constexpr uint32_t depth = 0x7c;
	const Surface surface = self.form().surface();
	civ3::storage_t<char[12]> digits_storage{};
	const gaddr<char> digits = civ3::local_view<char[12]>(digits_storage).ptr();
	const DrawingFont heads = ui::font_get_at(c, depth, 0x12, 0, 0);
	set_font(c, depth, surface, heads);
	table_text_style(c, depth, surface, 0x80000000u);
	const int32_t left = (screen_width(c) - self.width()) / 2 + 0xc4;
	const int32_t top = (screen_height(c) - self.height()) / 2 + 0x64;
	draw_text(c, depth, surface, heads, label(c, scenario_label), left, top + 0x19);
	draw_text(c, depth, surface, heads, label(c, score_label), left + score_column, top + 0x19);
	draw_text(c, depth, surface, heads, label(c, civilization_label), left + civilization_column, top + 0x19);
	draw_text(c, depth, surface, heads, label(c, difficulty_label), left + difficulty_column, top + 0x19);
	rule_style(c, depth);
	direct_at<engine::opengl_set_color>(c, depth, the_line_renderer(c), 0x80000000u);
	for (const int32_t below : {0x31, 0x34}) {
		const int32_t y = top + below;
		direct_at<engine::opengl_draw_line>(c, depth, the_line_renderer(c), left - 0x14, y, left + 0x26c, y);
	}
	const DrawingFont rows = ui::font_get_at(c, depth, 0xc, 0, 0);
	set_font(c, depth, surface, rows);
	const CampaignRecord record = the_campaign_record(c);
	bool next_shown = false;
	int32_t y = top + 0x49;
	for (int32_t k = 0; k < record.count(); ++k, y += row_step) {
		const CampaignEntry e = record.entry(k);
		rule_style(c, depth);
		table_text_style(c, depth, surface, 0x80000000u);
		if (direct_at<score>(c, depth, int32_t{e.score()}, int32_t{e.difficulty()}) > 0) {
			draw_text(c, depth, surface, rows, e.name().ptr(), left, y);
			crt::write_decimal(c, digits.as<char>(), direct_at<score>(c, depth, int32_t{e.score()}, int32_t{e.difficulty()}));
			civ3::temp_str(c).bytes()[0] = 0;
			draw_text(c, depth, surface, rows, digits.as<const char>(), left + score_column, y);
			if (!e.civilization_name().bytes()[0].get()) {
				const biq::Civilization civ = civ3::the_scenario(c).civilizations()[u32(e.civilization())];
				civ3::bytes_of(e.civilization_name()).strcpy(Bytes(c, civ.get_noun_at(c, depth)));
			}
			draw_text(c, depth, surface, rows, e.civilization_name().ptr(), left + civilization_column, y);
			if (!e.difficulty_name().bytes()[0].get()) {
				const biq::Difficulty level = civ3::the_scenario(c).difficulties()[u32(e.difficulty())];
				civ3::bytes_of(e.difficulty_name()).strcpy(civ3::bytes_of(level.name()));
			}
			draw_text(c, depth, surface, rows, e.difficulty_name().ptr(), left + difficulty_column, y);
		} else {
			if (!next_shown && direct_at<screen_find_next>(c, depth, self, e.name().ptr().as<const char>())) {
				const Window next = self.next_button().control().form().window();
				direct_at<engine::window_move>(c, depth, next, u32(left + difficulty_column), u32(y - 0xb));
				next.open_at(c, depth, 0);
				next_shown = true;
			}
			draw_text(c, depth, surface, rows, e.name().ptr(), left, y);
			table_text_style(c, depth, surface, 0x80004210u);
			draw_text(c, depth, surface, rows, label(c, unplayed_label), left + score_column, y);
		}
	}
}

// The first file of Conquests!' folder for the campaign `name`, its path
// into the screen's next_path, found with a scenario screen on the frame
// (of Conquests!' folder).
bool screen_find_next(Cpu& c, CampaignScreen self, gaddr<const char> name) {
	constexpr uint32_t depth = 0x291c;
	civ3::storage_t<ScenarioScreen> screen_storage{};
	const ScenarioScreen screen = civ3::local_view<ScenarioScreen>(screen_storage);
	direct_at<ui::scenario_screen_construct>(c, depth, screen, 0);
	const bool found = direct_at<scenario_list::find>(c, depth, screen, name);
	if (found) civ3::bytes_of(self.next_path()).strcpy(civ3::bytes_of(screen.path()));
	civ3::direct_at<civ3::ui::scenario_screen_destruct>(c, depth, screen);
	return found;
}

// A button (its vtable's slot 0xd4): each plays the click and closes the
// screen; the Hall of Fame's shows it then, and Next's makes the show's
// result 1.
void screen_button(Cpu& c, CampaignScreen self, int32_t id) {
	constexpr uint32_t depth = 4;
	if (id != exit_id && id != hall_of_fame_id && id != next_id) return;
	direct_at<game::play_sound_effect>(c, depth, 0u);
	self.form().window().close_at(c, depth);
	if (id == hall_of_fame_id) direct_at<hall_show>(c, depth, the_hall_of_fame(c));
	else if (id == next_id) self.result() = 1;
}

uint32_t screen_key_down(Cpu& c, Form self, int32_t, int32_t key) {
	constexpr uint32_t depth = 0;
	if (key == key_escape) direct_at<game::play_sound_effect>(c, depth, 1u);
	else if (key == key_return) direct_at<game::play_sound_effect>(c, depth, 0u);
	else return 1;
	self.window().end_modal_at(c, depth);
	self.window().close_at(c, depth);
	direct_at<engine::form_reset>(c, depth, self);
	return 1;
}

// A child list box's row chosen (its vtable's slot 0x10c, which only
// list_box_chosen calls, on the box's parent): Exit's button. The screen
// has no list box, so nothing calls it.
uint32_t screen_list_chosen(Cpu& c, CampaignScreen self, int32_t) {
	self.form().window().invoke_button(c, exit_id);
	return 0u;
}

} // namespace civ3::hall_of_fame

CIV3_ADAPTER(campaign_screen_construct, civ3::hall_of_fame::screen_construct);
CIV3_ADAPTER(campaign_screen_destruct, civ3::hall_of_fame::screen_destruct);
CIV3_ADAPTER(campaign_screen_show, civ3::hall_of_fame::screen_show);
CIV3_ADAPTER(campaign_screen_paint, civ3::hall_of_fame::screen_paint);
CIV3_ADAPTER(campaign_screen_draw_table, civ3::hall_of_fame::screen_draw_table);
CIV3_ADAPTER(campaign_screen_find_next, civ3::hall_of_fame::screen_find_next);
CIV3_ADAPTER(campaign_screen_button, civ3::hall_of_fame::screen_button);
CIV3_ADAPTER(campaign_screen_list_chosen, civ3::hall_of_fame::screen_list_chosen);
CIV3_ADAPTER(campaign_screen_key_down, civ3::hall_of_fame::screen_key_down);
