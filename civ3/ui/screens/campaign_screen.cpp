// The Campaigns screen (civ3/include/civ3/game/hall_of_fame.h's
// CampaignScreen): its constructor, its set-up, its show and run, its paint and its
// table of the campaigns' record, the search for the next campaign's file,
// and its buttons.
//
// The paint's title rectangle, the table's score text and the search's
// scenario screen are where the original's frames have them: their
// addresses go to the callees.

#include "civ3/crt/runtime.h"
#include "civ3/game/paths.h"
#include "civ3/ui/front_end.h"
#include "civ3/ui/main_screen.h"
#include "civ3/crt/strings.h"
#include "civ3/engine/files.h"
#include "civ3/engine/drawing.h"
#include "civ3/engine/window.h"
#include "civ3/engine/sprites.h"
#include "civ3/engine/startup.h"
#include "civ3/engine/text.h"
#include "civ3/game/audio.h"
#include "civ3/game/biq/civilization.h"
#include "civ3/game/biq/difficulty.h"
#include "civ3/ui/hall_of_fame_screen.h"
#include "civ3/game/scenario.h"
#include "civ3/ui/scenario_list.h"
#include "civ3/guest/bytes.h"
#include "civ3/ui/game_popup.h"
#include "civ3/ui/scenario_screen.h"
#include "civ3/ui/ui_styles.h"

namespace {
namespace source_literals {

CIV3_STRING(str_campaign_background, "art\\Advisors\\CampRecBG.pcx");
CIV3_STRING(str_campaign_buttons, "art\\interface\\campRec.pcx");

} // namespace source_literals
} // namespace

namespace {

namespace engine = civ3::engine;
using civ3::Bytes;
using civ3::CampaignEntry;
using civ3::CampaignRecord;
using civ3::CampaignScreen;
using civ3::DrawingFont;
using civ3::HallOfFame;
using civ3::Surface;
using civ3::gaddr;
int32_t screen_width() { return static_cast<int32_t>(civ3::the_scenario().screen_width().get()); }
int32_t screen_height() { return static_cast<int32_t>(civ3::the_scenario().screen_height().get()); }

// The labels of #CAMPAIGN_RECORD (campaign_labels, lines of 0x104): the
// title, the table's heads (the scenario, the score, the civilization and
// the difficulty) and an unplayed campaign's score.
constexpr uint32_t label_size = 0x104;
constexpr uint32_t title_label = 0, scenario_label = 3, score_label = 6, civilization_label = 4, difficulty_label = 5,
                   unplayed_label = 7;
CIV3_GLOBAL(campaign_labels, campaign_labels, char[19][label_size]);
CIV3_GLOBAL(the_hall_of_fame, hall_of_fame, HallOfFame);

gaddr<const char> label(uint32_t k) { return campaign_labels()[k].ptr(); }

// The table's columns past its left (the background's, + 0xc4), and its
// rows' step.
constexpr int32_t score_column = 0xd8, civilization_column = 0x14a, difficulty_column = 0x1fe, row_step = 0x18;
// The screen's buttons' ids (campaign_screen_init's): Exit, the Hall of
// Fame, Next.
constexpr int32_t exit_id = 2, hall_of_fame_id = 3, next_id = 4;
// The Next button's size, and its sprites' in campRec.pcx, one below the
// other.
constexpr uint32_t next_width = 0x56, next_height = 0x18;
// The keys that close it: Escape (with the sound of a cancel) and Return.
constexpr int32_t key_escape = 0x1b, key_return = 0xd;

void to_temp(gaddr<const char> src) { civ3::bytes_of(civ3::temp_str()).strcpy(Bytes(src)); }
int32_t temp_length() {
	return static_cast<int32_t>(civ3::bytes_of(civ3::temp_str()).str().size());
}

// The text of src is drawn by way of temp_str.
void draw_text(Surface surface, DrawingFont font, gaddr<const char> src, int32_t x, int32_t y) {
	to_temp(src);
	engine::surface_draw_text_at(surface, font, civ3::temp_str().ptr().as<const char>(), static_cast<uint32_t>(x), static_cast<uint32_t>(y), temp_length());
}

void set_font(Surface surface, DrawingFont font) {
	const DrawingFont none(0);
	engine::surface_set_font(surface, font, none, none, none);
}

// The screen's colours are RGB555's: the originals ask jgl's IsRGB565 (slot
// 0xb4) for each, even black, which answers 0 (jgl/include/jgl/surface.h,
// SurfaceFormat).
void table_text_style(Surface surface, uint32_t color) {
	engine::surface_set_style0(surface, color, 0xffffffffu, 2, 2);
}

// The renderer's line set up for the table's rules: half opaque, of 6, black.
void rule_style() {
	const civ3::LineRenderer line = civ3::the_line_renderer();
	engine::opengl_set_opacity(line, uint8_t{0x80});
	engine::opengl_set_line_width(line, 6);
}

} // namespace

namespace civ3::hall_of_fame {

CampaignScreen screen_construct(CampaignScreen self) {
	engine::form_construct(self.form());
	engine::sprite_construct(self.background());
	ui::button_construct(self.exit_button());
	ui::button_construct(self.hall_of_fame_button());
	crt::eh_vector_constructor_iterator(self.next_images().ptr(), Sprite::size, 3, code_of<&engine::sprite_construct>(), code_of<&engine::sprite_destruct>());
	ui::button_construct(self.next_button());
	const Form form = self.form();
	form.window().vtable() = CIV3_VTABLE(campaign_screen_vtable);
	form.surface().vtable() = CIV3_VTABLE(campaign_screen_part_vtable);
	return self;
}

// Its destructor at the exit: its vtables, then its members from the last,
// the buttons' destructors inlined.
void screen_destruct(CampaignScreen self) {
	const Form form = self.form();
	form.window().vtable() = CIV3_VTABLE(campaign_screen_vtable);
	form.surface().vtable() = CIV3_VTABLE(campaign_screen_part_vtable);
	ui::button_destruct(self.next_button());
	crt::eh_vector_destructor_iterator(self.next_images().ptr(), Sprite::size, 3, code_of<&engine::sprite_destruct>());
	ui::button_destruct(self.hall_of_fame_button());
	ui::button_destruct(self.exit_button());
	self.background().vtable() = CIV3_VTABLE(sprite_vtable);
	engine::sprite_release(self.background());
	engine::form_destruct(form);
}

// The screen set up (campaign_screen_init): its record read again (or
// made), the background and the buttons, the Hall of Fame and Next ones
// only with `show_next`. 1. The surface, the record's mapped file and the
// rectangle are where the original's frame has them.
bool screen_init(CampaignScreen screen, uint8_t show_next) {
	civ3::storage_t<Surface> surface_storage{};
	civ3::storage_t<MappedFile> mapped_storage{};
	civ3::storage_t<UiRect> rect_storage{};
	const Surface surface = civ3::local_view<Surface>(surface_storage);
	civ3::engine::surface_construct(surface);
	screen.show_next() = show_next;
	const CampaignRecord record = the_campaign_record();
	const MappedFile mapped = civ3::local_view<MappedFile>(mapped_storage);
	hall_of_fame::record_read(record, mapped);
	const auto resolve = [&](gaddr<const char> name) {
		return paths::scenario_resolve(the_scenario(), name, true);
	};
	civ3::engine::surface_init(surface, static_cast<uint32_t>(civ3::the_scenario().screen_width().get()), static_cast<uint32_t>(civ3::the_scenario().screen_height().get()), 0, 1, 0, 0);
	civ3::engine::pcx_read(surface, resolve(::source_literals::str_campaign_background.ptr()), civ3::Palette::none(), 0, 0x100, 1);
	// The background's sprite of the whole picture, by its image's size (the
	// surface's +4, an object of jgl's, whose vtable gives it).
	int32_t width = 0, height = 0;
	if (const JglSurface image(surface.jgl_surface()); image) {
		height = image.height();
		width = image.width();
	}
	engine::sprite_copy_surface(screen.background(), surface, 0, 0, width, height, 1, 1);
	engine::surface_release(surface);
	const UiRect rect = civ3::local_view<UiRect>(rect_storage);
	rect.left() = 0;
	rect.top() = 0;
	rect.right() = the_scenario().screen_width().get();
	rect.bottom() = the_scenario().screen_height().get();
	engine::window_set_rect(screen.form(), rect, nullptr, 0u, Window(0), Window(0), engine::WindowFrameMetrics(0));
	const auto half = [](int32_t dimension, int32_t size) {
		return static_cast<int32_t>(static_cast<uint32_t>(dimension) - static_cast<uint32_t>(size)) / 2;
	};
	const int32_t left = half(the_scenario().screen_width(), screen.width());
	const int32_t top = half(the_scenario().screen_height(), screen.height());

	// The four calls leave their arguments on the stack until the last.
	civ3::engine::window_set_host(screen.as<civ3::Window>());
	civ3::engine::window_show(screen.as<civ3::Window>());
	civ3::engine::window_set_host(civ3::the_main_screen().as<civ3::Window>());
	civ3::engine::window_show(civ3::the_main_screen().as<civ3::Window>());
	const auto images = [](Button button, Array<Sprite, 3> sprites) {
		for (uint32_t k = 0; k < 3; ++k) button.images()[k] = sprites[k];
	};
	if (show_next) {
		const Button hall = screen.hall_of_fame_button();
		const Array<Sprite, 3> sprites = ok_button_sprites();
		ui::button_create(hall, nullptr, 3, left + 0x3c0, top + 0x2da, sprites[0].width(), sprites[0].height(), screen.ptr(), 0);
		images(hall, sprites);
		ui::button_set_tooltip(hall, label(1));
		engine::pcx_read(surface, resolve(::source_literals::str_campaign_buttons.ptr()), Palette::none(), 0, 0x100, 2);
		const Array<Sprite, 3> next_images = screen.next_images();
		for (uint32_t k = 0; k < 3; ++k)
			engine::sprite_from_surface(next_images[k], surface, 0, static_cast<int32_t>(k * next_height), next_width, next_height, 1, 1);
		const Button next = screen.next_button();
		ui::button_create(next, label(8), 4, left + 200, top + 10, next_width, next_height, screen.ptr(), 0);
		images(next, next_images);
		ui::button_set_tooltip(next, label(9));
		next.control().form().window().close();
	}
	const Button exit = screen.exit_button();
	const Array<Sprite, 3> sprites = close_button_sprites();
	ui::button_create(exit, nullptr, 2, left + 0x3de, top + 0x2da, sprites[0].width(), sprites[0].height(), screen.ptr(), 0);
	images(exit, sprites);
	ui::button_set_tooltip(exit, label(2));
	engine::surface_destruct(surface);
	return true;
}

int32_t screen_show(CampaignScreen self, uint8_t show_next) {
	self.result() = 0;
	if (screen_init(self, show_next)) {
		civ3::ui::window_open(self.form().window(), 0);
		ui::close_popups(false);
		self.form().window().run(0, 0, 0);
	}
	return self.result();
}

// The background centred on the screen, the title in its box (spread as
// the labels' texts are), the table, and the buttons redrawn: the Hall of
// Fame's where it shows, and Exit.
void screen_paint(CampaignScreen self) {
	const Surface surface = self.form().surface();
	civ3::storage_t<Clip> rect_storage{};
	const Clip rect = civ3::local_view<Clip>(rect_storage);
	const int32_t x = (screen_width() - self.width()) / 2, y = (screen_height() - self.height()) / 2;
	engine::opengl_init(the_line_renderer(), surface);
	engine::form_clear(self.form(), 0x80000000u);
	engine::sprite_draw(self.background(), surface, static_cast<uint32_t>(x), static_cast<uint32_t>(y), Palette::none());
	set_font(surface, ui::font_get(0x18, 0));
	table_text_style(surface, 0x80000000u);
	to_temp(label(title_label));
	rect.left() = 0xf7;
	rect.top() = 0x1a;
	rect.right() = 0x309;
	rect.bottom() = 0x34;
	engine::text_spread(temp_str().ptr().as<char>(), label_size, uint8_t{0x20}, 2u);
	engine::surface_draw_text_in_rect(surface, temp_str().ptr().as<const char>(), rect, temp_length());
	screen_draw_table(self);
	if (self.show_next()) self.hall_of_fame_button().control().form().window().refresh();
	self.exit_button().control().form().window().refresh();
}

// The table: its heads in a font of 18 and two rules under them, then a row
// in a font of 12 for each entry of the record in use: a won campaign's
// name, score (weighed by its difficulty), civilization and difficulty
// (their names kept in the entry the first time); an unplayed one's name
// and the unplayed label, in grey, the first of them that has its next file
// with the Next button shown by it.
void screen_draw_table(CampaignScreen self) {
	const Surface surface = self.form().surface();
	civ3::storage_t<char[12]> digits_storage{};
	const gaddr<char> digits = civ3::local_view<char[12]>(digits_storage).ptr();
	const DrawingFont heads = ui::font_get(0x12, 0);
	set_font(surface, heads);
	table_text_style(surface, 0x80000000u);
	const int32_t left = (screen_width() - self.width()) / 2 + 0xc4;
	const int32_t top = (screen_height() - self.height()) / 2 + 0x64;
	draw_text(surface, heads, label(scenario_label), left, top + 0x19);
	draw_text(surface, heads, label(score_label), left + score_column, top + 0x19);
	draw_text(surface, heads, label(civilization_label), left + civilization_column, top + 0x19);
	draw_text(surface, heads, label(difficulty_label), left + difficulty_column, top + 0x19);
	rule_style();
	engine::opengl_set_color(the_line_renderer(), 0x80000000u);
	for (const int32_t below : {0x31, 0x34}) {
		const int32_t y = top + below;
		engine::opengl_draw_line(the_line_renderer(), left - 0x14, y, left + 0x26c, y);
	}
	const DrawingFont rows = ui::font_get(0xc, 0);
	set_font(surface, rows);
	const CampaignRecord record = the_campaign_record();
	bool next_shown = false;
	int32_t y = top + 0x49;
	for (int32_t k = 0; k < record.count(); ++k, y += row_step) {
		const CampaignEntry e = record.entry(k);
		rule_style();
		table_text_style(surface, 0x80000000u);
		if (score(int32_t{e.score()}, int32_t{e.difficulty()}) > 0) {
			draw_text(surface, rows, e.name().ptr(), left, y);
			crt::write_decimal(digits.as<char>(), score(int32_t{e.score()}, int32_t{e.difficulty()}));
			civ3::temp_str().bytes()[0] = 0;
			draw_text(surface, rows, digits.as<const char>(), left + score_column, y);
			if (!e.civilization_name().bytes()[0].get()) {
				const biq::Civilization civ = civ3::the_scenario().civilizations()[e.civilization()];
				civ3::bytes_of(e.civilization_name()).strcpy(Bytes(civ.get_noun()));
			}
			draw_text(surface, rows, e.civilization_name().ptr(), left + civilization_column, y);
			if (!e.difficulty_name().bytes()[0].get()) {
				const biq::Difficulty level = civ3::the_scenario().difficulties()[e.difficulty()];
				civ3::bytes_of(e.difficulty_name()).strcpy(civ3::bytes_of(level.name()));
			}
			draw_text(surface, rows, e.difficulty_name().ptr(), left + difficulty_column, y);
		} else {
			if (!next_shown && screen_find_next(self, e.name().ptr().as<const char>())) {
				const Window next = self.next_button().control().form().window();
				engine::window_move(next, static_cast<uint32_t>(left + difficulty_column), static_cast<uint32_t>(y - 0xb));
				next.open(0);
				next_shown = true;
			}
			draw_text(surface, rows, e.name().ptr(), left, y);
			table_text_style(surface, 0x80004210u);
			draw_text(surface, rows, label(unplayed_label), left + score_column, y);
		}
	}
}

// The first file of Conquests!' folder for the campaign `name`, its path
// into the screen's next_path, found with a scenario screen on the frame
// (of Conquests!' folder).
bool screen_find_next(CampaignScreen self, gaddr<const char> name) {
	civ3::storage_t<ScenarioScreen> screen_storage{};
	const ScenarioScreen screen = civ3::local_view<ScenarioScreen>(screen_storage);
	ui::scenario_screen_construct(screen, 0);
	const bool found = scenario_list::find(screen, name);
	if (found) civ3::bytes_of(self.next_path()).strcpy(civ3::bytes_of(screen.path()));
	civ3::ui::scenario_screen_destruct(screen);
	return found;
}

// A button (its vtable's slot 0xd4): each plays the click and closes the
// screen; the Hall of Fame's shows it then, and Next's makes the show's
// result 1.
void screen_button(CampaignScreen self, int32_t id) {
	if (id != exit_id && id != hall_of_fame_id && id != next_id) return;
	game::play_sound_effect(0u);
	self.form().window().close();
	if (id == hall_of_fame_id) hall_show(the_hall_of_fame());
	else if (id == next_id) self.result() = 1;
}

uint32_t screen_key_down(Form self, int32_t, int32_t key) {
	if (key == key_escape) game::play_sound_effect(1u);
	else if (key == key_return) game::play_sound_effect(0u);
	else return 1;
	self.window().end_modal();
	self.window().close();
	engine::form_reset(self);
	return 1;
}

// A child list box's row chosen (its vtable's slot 0x10c, which only
// list_box_chosen calls, on the box's parent): Exit's button. The screen
// has no list box, so nothing calls it.
uint32_t screen_list_chosen(CampaignScreen self, int32_t) {
	self.form().window().invoke_button(exit_id);
	return 0u;
}

} // namespace civ3::hall_of_fame

