#pragma once

#include "civ3/engine/audio.h"
#include "civ3/guest/native.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/map_view.h"

// The advisors' form (the global advisors): the window that holds the six
// advisors' screens and the tabs that choose among them.
namespace civ3 {

struct AdvisorsForm : Form {
	static constexpr bool partial = true;
	Vtable class_vtable() const override;
	Vtable surface_class() const override;
	void delete_instance(uint32_t) override;
	uint32_t is_running_modal() override;
	uint32_t input_wheel(int32_t, int32_t, int32_t) override;
	uint32_t invoke_button(int32_t) override;
	void mouse_move(uint32_t, uint32_t) override;
	uint32_t left_button_up(int32_t, int32_t) override;
	uint32_t close() override;
	uint32_t key_down(uint32_t, int32_t) override;
	void paint() override;
	void right_up(uint32_t, uint32_t) override;
	void delete_owned(uint32_t) override;

	struct Advisor* screens[8];  // 0x0574, by index, six and two empty places
	FixedString<0x104> tab_names[7];   // 0x0594, the tabs' names, and the word after them
	FixedString<0x104> mood_names[4];  // 0x0cb0, the advisors' moods (#ADVISOR_MOODS), which a script line's condition may name
	FixedString<0x104> tip;            // 0x10c0, the hovered tab's tooltip
	FixedString<0x104> loaded_backgrounds[10]; // 0x11c4, the ten backgrounds' last-loaded paths
	FixedString<0x104> loaded_pictures[6]; // 0x1bec, the six advisors' pictures' last-loaded paths
	FixedString<0x104> loaded_tabs;    // 0x2204, the tabs' last-loaded path
	FixedString<0x104> loaded_close;   // 0x2308, the close button's last-loaded path
	FixedString<0x104> loaded_labels;  // 0x240c, the labels' last-loaded path
	int32_t current;                   // 0x2510, the screen shown
	int32_t hovered;                   // 0x2514, the tab under the mouse, or -1
	int32_t mood;                      // 0x2518, of the advisor's picture [guess]
	int32_t key_after;                 // 0x251c, a key to send on after it closes
	DrawingFont* plain_font;     // 0x2520, of size 10, from its start-up
	DrawingFont* bold_font;      // 0x2524
	// Its place on the screen, 1024 by 768 in the screen's middle, which its
	// screens take as theirs.
	int32_t area_left;                 // 0x2528
	int32_t area_top;                  // 0x252c
	int32_t area_right;                // 0x2530
	int32_t area_bottom;               // 0x2534
	Sprite background_sprites[10]; // 0x2538
	Sprite tab_sprites[6][3];    // 0x26f0, plain, hovered and selected
	Sprite close_pictures[3];  // 0x2a08
	Button dismiss_button;     // 0x2a8c
	Sprite advisor_pictures[96]; // 0x3160, by advisor, era and mood
	MapView advisor_map;        // 0x41e0
	CIV3_FIELDS(screens, tab_names, mood_names, tip, loaded_backgrounds, loaded_pictures, loaded_tabs, loaded_close,
	            loaded_labels, current, hovered, mood, key_after, plain_font, bold_font, area_left, area_top, area_right,
	            area_bottom, background_sprites, tab_sprites, close_pictures, dismiss_button, advisor_pictures, advisor_map)

	// Its sprites, 0x2c bytes each: its ten backgrounds (the last the word
	// box's), a tab's three (plain, hovered, shown) and the advisors'
	// pictures, by advisor, era and mood.
	static constexpr uint32_t backgrounds = 0x2538, word_box_sprite = 0x26c4, tabs = 0x26f0, pictures = 0x3160;
	static constexpr uint32_t sprite_size = sizeof(Sprite);
	// Its other members, as its destructor ends them.
	static constexpr uint32_t close_sprites = 0x2a08, close_button = 0x2a8c, map_view = 0x41e0;
	// A screen's slots: whether it may close, whether it shows itself when
	// chosen, a poll, a key, the mouse's, and one the form passes on.
	static constexpr uint32_t can_close = 0x178, shows_itself = 0x17c, poll = 0x118, key = 0x8c;
	static constexpr uint32_t mouse_move_slot = 0x6c, mouse_down_slot = 0x74, mouse_up_slot = 0x80, passed_on_slot = 0x64;
	// A screen's slot that makes it anew (Advisor::advisor_screen_made's, Advisor's 0x184),
	// which the form's start-up calls once it has given it its place.
	static constexpr uint32_t screen_made = 0x184;
	// A screen's slot that loads its own art, after the form's
	// (AdvisorsForm::load_all).
	static constexpr uint32_t load_art = 0x188;
	// The art's paths that the form read last, of 0x104 bytes each, which it
	// reads again only where they change (civ3/ui/scenario_art.cpp): the ten
	// backgrounds', the six advisors' pictures', the science advisor's
	// industrial background's, the tabs', the close button's and the labels'
	// (Text\labels.txt's ADVISORS, the tabs' names, and ADVISOR_MOODS, four
	// lines at `moods`); and the industrial background's sprite.
	static constexpr uint32_t background_paths = 0x11c4, picture_paths = 0x1bec, industrial_path = 0x18e0,
	                          tabs_path = 0x2204, close_path = 0x2308, labels_path = 0x240c, moods = 0xcb0,
	                          industrial_background = 0x266c;

	// The screen shown refreshed, and shown if it asks to be; the science
	// advisor's (5) refreshed once more through its own slot.
	void refresh_shown();

	// Whether the screen shown agrees to close; it is closed if so, and the
	// map told to redraw (the global map_redraw).
	bool can_close_shown();

	// A poll of the window (slot 0x118): the network's, then the screen's,
	// but for screen 6, which has none.
	int32_t poll_shown();

	// A key (slot 0x8c): the screen's first; Return and Escape close the form,
	// F1 to F6 choose a tab, F7 to F11 close it and leave the key to be sent on
	// to the main screen. Always 1.
	int32_t on_key(int32_t character, int32_t key);

	// The mouse (slots 0x74, 0x6c and 0x80): a left release chooses the tab under it,
	// a move lights it, and each goes on to the screen, in its coordinates.
	void left_up(int32_t x, int32_t y);
	void move(int32_t x, int32_t y);
	void right_click(int32_t x, int32_t y);

	// The tab under the mouse lit with its tooltip, the last one put back.
	// Whether there is one.
	bool hover_tabs(int32_t x, int32_t y);

	// The form's button (slot 0xd4): its first closes the form.
	void button(int32_t id);

	// Slot 0x64, for a screen that is shown.
	void pass_on(uint32_t a, uint32_t b, uint32_t d);

	// Its close (slot 8), where the screen agrees.
	void close_form();

	// The advisor `which` chosen, and the form opened, run till it closes where
	// it is not shown; a key left for the main screen then posted to it.
	void open_advisor(int32_t which);

	// The advisors' form (0x0049db60): its window of 1024 by 768 in the screen's
	// middle, a child of the main screen; no tooltip and no tab hovered; its
	// fonts of size 10, plain and bold; its place, which each of its screens is
	// given as its own place with the form as parent, then its slot 0x184 [what:
	// not known]; the advisor's mood 0.
	void init();
	// The advisors' place (area_left to area_bottom): 1024 by 768 in the
	// screen's middle.
	void place_area();
	// The advisors' texts (0x0049cb60), their art (0x0049cca0) and both with
	// each screen's own (0x0049dc70).
	void load_texts();
	void load();
	void load_all();
	// A script line's condition (0x0049dca0) read from `line`: up to twice,
	// an advisor's name (one of the six tabs') and a mood (one of the four),
	// each where the line starts with it, case aside, and then skipped with
	// the spaces after it; their indexes kept at `advisor` and `mood` (0 where
	// none is found), either of which may be null.
	void evaluate(char* line, int32_t* advisor, int32_t* mood);
	// The advisors' pictures and backgrounds released, each screen's rows and
	// sprites freed through its slot 0x180 and its cursor refreshed, and the
	// form reset (0x0049dad0, the run's).
	void free_art();
	void destruct();
};

namespace ui {

// Its constructor.
AdvisorsForm* advisors_construct(AdvisorsForm* self);

} // namespace ui
} // namespace civ3

namespace civ3::ui {

uint32_t map_view_tile_destruct(MapViewTile* record);
MapView* map_view_construct(MapView* view);

} // namespace civ3::ui
