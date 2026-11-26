// The city governor's dialog (GOVERNOR_WIN, the global `governor`): the
// city screen's governor button, its key and the main screen's menu of a
// city open it on a city of the person on the screen (governor_open). Its
// General tab has the governor's seven bits (labels.txt's "Manage citizen
// moods" to "Never build Small Wonders"), each Yes or No; its Production
// tab the fifteen kinds of builds ("Produce Offensive Ground Units" to
// "Produce Culture"), each Never, Sometimes or Often. Each row also has the
// cities it applies to: this city, all the person's, or those on its
// landmass. OK (or RETURN) applies them (governor_apply), and with the
// check box "Default Setting for New Cities" makes them the new game's
// defaults too; the close button (or ESC) leaves the cities as they were.
#pragma once

#include "civ3/engine/flc.h"
#include "civ3/game/city.h"
#include "civ3/guest/native.h"
#include "civ3/ui/check_box.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/picker.h"
#include "civ3/ui/regions.h"
#include "civ3/guest/view.h"

namespace civ3 {

// The dialog's picker (constructor 0x0053e0a0, vtable
// governor_picker_vtable): a picker that knows which of the dialog's rows
// and columns it is, whose open (slot 0) and choice (slot 8) are the
// dialog's.
struct GovernorPickerLayout {
	uint8_t base[0x34bc];              // 0x0000, the Picker
	// The control's id: of the General tab's choices 0 to 6 and of their
	// cities 7 to 13, of the Production tab's choices 14 to 28 and of their
	// cities 29 to 43; 0 from the constructor.
	int32_t id;                        // 0x34bc
};
static_assert(offsetof(GovernorPickerLayout, id) == 0x34bc);
static_assert(sizeof(GovernorPickerLayout) == 0x34c0);

struct GovernorPicker : View<GovernorPicker, GovernorPickerLayout> {
	using View::View;
	CIV3_FIELDS(base, id)

	Picker picker() const { return as<Picker>(); }

	static constexpr uint32_t size = sizeof(GovernorPickerLayout);
};

// The dialog (constructor 0x0053ab00, vtables 0x0066ce90 and, of its
// surface, 0x0066ce78), 0x943d8 bytes: the global `governor`, whose dialog
// only the city screen and the main screen open.
struct GovernorLayout {
	embed<Form> form;                  // 0x00000
	embed<CheckBox> defaults_box;      // 0x00574, "Default Setting for New Cities"
	embed<Sprite> sprite_c08;          // 0x00c08, which the constructor constructs and nothing draws
	int32_t city;                      // 0x00c34, the city's id (governor_city), which the callers set
	// The tab under the pointer (Tab, or 0 for none) and the one the last
	// refresh was asked for; the button under it (Button) and the OK and
	// close buttons' sprites (1 where the pointer is over it).
	int32_t hover_tab;                 // 0x00c38
	int32_t hover_tab_shown;           // 0x00c3c
	int32_t hover_button;              // 0x00c40
	int32_t ok_sprite;                 // 0x00c44
	int32_t close_sprite;              // 0x00c48
	char texts[37][0x104];             // 0x00c4c, labels.txt's #GOVERNOR_WIN, by Text
	int32_t tab;                       // 0x031e0, 0 General, 1 Production
	// The General tab's pickers, by row: the choices in 0 to 6 and their
	// cities in 7 to 13; and the Production tab's, the choices in 0 to 14
	// and their cities in 15 to 29.
	embed<GovernorPicker> general_pickers[14];     // 0x031e4
	embed<GovernorPicker> production_pickers[30];  // 0x31464
	// What each shows: the General tab's 0 No or 1 Yes, the Production
	// tab's 0 Never, 1 Sometimes or 2 Often, and their cities' Scope.
	int32_t general[14];               // 0x942e4
	int32_t production[30];            // 0x9431c
	int32_t open_picker;               // 0x94394, the id of the picker shown open, or -1
	// Where the tabs' names and the buttons are, their right and bottom
	// edges inside.
	embed<UiRect> general_tab_rect;    // 0x94398
	embed<UiRect> production_tab_rect; // 0x943a8
	embed<UiRect> ok_rect;             // 0x943b8
	embed<UiRect> close_rect;          // 0x943c8
};
static_assert(offsetof(GovernorLayout, defaults_box) == 0x574);
static_assert(offsetof(GovernorLayout, sprite_c08) == 0xc08);
static_assert(offsetof(GovernorLayout, city) == 0xc34);
static_assert(offsetof(GovernorLayout, hover_tab) == 0xc38);
static_assert(offsetof(GovernorLayout, hover_button) == 0xc40);
static_assert(offsetof(GovernorLayout, close_sprite) == 0xc48);
static_assert(offsetof(GovernorLayout, texts) == 0xc4c);
static_assert(offsetof(GovernorLayout, tab) == 0x31e0);
static_assert(offsetof(GovernorLayout, general_pickers) == 0x31e4);
static_assert(offsetof(GovernorLayout, production_pickers) == 0x31464);
static_assert(offsetof(GovernorLayout, general) == 0x942e4);
static_assert(offsetof(GovernorLayout, production) == 0x9431c);
static_assert(offsetof(GovernorLayout, open_picker) == 0x94394);
static_assert(offsetof(GovernorLayout, general_tab_rect) == 0x94398);
static_assert(offsetof(GovernorLayout, production_tab_rect) == 0x943a8);
static_assert(offsetof(GovernorLayout, ok_rect) == 0x943b8);
static_assert(offsetof(GovernorLayout, close_rect) == 0x943c8);
static_assert(sizeof(GovernorLayout) == 0x943d8);

struct Governor : View<Governor, GovernorLayout> {
	using View::View;
	CIV3_FIELDS(form, defaults_box, sprite_c08, city, hover_tab, hover_tab_shown, hover_button, ok_sprite, close_sprite,
	            texts, tab, general_pickers, production_pickers, general, production, open_picker, general_tab_rect,
	            production_tab_rect, ok_rect, close_rect)

	// The rows of each tab, and the columns of each row: its choice and
	// the cities that it applies to.
	static constexpr int32_t general_rows = 7, production_rows = 15;
	// `hover_tab`'s values.
	enum Tab : int32_t { no_tab = 0, general_tab = 1, production_tab = 2 };
	// `hover_button`'s values.
	enum Hover : int32_t { no_button = 0, ok_button = 1, close_button = 2 };
	// The cities a row applies to: the cities column's choices.
	enum Scope : int32_t { this_city = 0, all_cities = 1, continental_cities = 2 };
	// The Production tab's choices.
	enum Build : int32_t { never = 0, sometimes = 1, often = 2 };
	// The lines of #GOVERNOR_WIN that the dialog shows, by their index.
	enum Text : uint32_t {
		title = 0, general_title = 1, production_title = 2, first_setting = 3, first_kind = 10, never_text = 25,
		sometimes_text = 26, often_text = 27, this_city_text = 28, all_cities_text = 29, continental_text = 30,
		in_text = 34, no_text = 35, yes_text = 36,
	};
	static constexpr uint32_t text_count = 37;
};

namespace ui {

// The dialog's constructor (0x0053ab00): its form's, its check box's, its
// sprite's and its pickers' (governor_picker_construct, the picker's
// destructor for an unwinding, which the game never does), then its
// vtables. Its `this`. The static constructor (0x0053aad0) constructs the
// global `governor` with it and gives atexit its destructor (0x0053aaf0).
Governor governor_construct(rc::Cpu& c, Governor self);
// Its destructor (0x0053b6b0): its vtables, its pickers' destructors, the
// last first, its sprite's, its check box's, then its form's.
void governor_destruct(rc::Cpu& c, Governor self);
// The picker open closed (0x0053dff0), and none open; the callers call it
// only where one is (open_picker is not -1), the ids of the pickers being
// 0 to 43.
void governor_close_picker(rc::Cpu& c, Governor self);
// The dialog's picker's constructor (0x0053e0a0): the picker's, then its
// vtable, and its id 0. Its `this`.
GovernorPicker governor_picker_construct(rc::Cpu& c, GovernorPicker self);

// governor_open (0x0053b5c0): the dialog set up for its city, opened and
// run, the popups closed first.
void governor_open(rc::Cpu& c, Governor self);
// Its set-up (0x0053abe0): the background read and let go, its window, its
// texts from labels.txt, its buttons' places, the city's settings, its
// pickers made, each showing its setting, and the check box.
void governor_setup(rc::Cpu& c, Governor self);
// The city's settings read into the pickers' (0x0053c1a0): its governor's
// bits, and for each kind of build Never, Often or Sometimes; the cities
// columns this city.
void governor_read_city(rc::Cpu& c, Governor self);
// The settings applied (0x0053c820) to the city `city_id` of `player` and
// to the cities their columns name, then to the new game's defaults where
// the check box is checked and the player is the person on the screen.
// `general` and `production` are the arrays the dialog's pickers show
// (governor's; a network message's copy for a city of another person).
void governor_apply(rc::Cpu& c, Governor self, int32_t city_id, int32_t player, gaddr<int32_t> general,
                    gaddr<int32_t> production);
// The dialog drawn (slot 0x58): the frame, the title and tabs, the rows'
// names and the buttons, and its pickers shown.
void governor_draw(rc::Cpu& c, Governor self);
// The title and the tabs' names drawn (0x0053b780), and the tabs' places
// kept for the pointer.
void governor_draw_tabs(rc::Cpu& c, Governor self);
// The rows' names of the tab shown drawn (0x0053bf30), the check box
// refreshed and its text drawn.
void governor_draw_labels(rc::Cpu& c, Governor self);
// The pickers of the tab shown (0x0053de60): every one's field closed, then
// those of the tab reset to their settings.
void governor_show_pickers(rc::Cpu& c, Governor self);
// The pointer moved (slot 0x6c): the tab and the button under it.
void governor_on_move(rc::Cpu& c, Governor self, int32_t x, int32_t y);
// The left button (slot 0x74): the open picker closed, a tab chosen, or OK
// or close pressed.
void governor_on_left(rc::Cpu& c, Governor self, int32_t x, int32_t y);
// A key (slot 0x8c): RETURN applies the settings and closes, ESC closes.
int32_t governor_on_key(rc::Cpu& c, Governor self, int32_t character, int32_t key);
// A picker opened (its slot 0): the one open before closed, its drop
// list's frame drawn; picker_open's result.
uint32_t governor_picker_open(rc::Cpu& c, GovernorPicker self);
// A picker's choice made (its slot 8): the setting it shows, the dialog
// refreshed and no picker open.
void governor_picker_chosen(rc::Cpu& c, GovernorPicker self);

} // namespace ui
} // namespace civ3

CIV3_NATIVE(thiscall, civ3::ui::governor_construct, governor_construct);
CIV3_NATIVE(thiscall, civ3::ui::governor_destruct, governor_destruct);
CIV3_NATIVE(thiscall, civ3::ui::governor_close_picker, governor_close_picker);
CIV3_NATIVE(thiscall, civ3::ui::governor_picker_construct, governor_picker_construct);
CIV3_NATIVE(thiscall, civ3::ui::governor_open, governor_open);
CIV3_NATIVE(thiscall, civ3::ui::governor_setup, governor_setup);
CIV3_NATIVE(thiscall, civ3::ui::governor_read_city, governor_read_city);
CIV3_NATIVE(thiscall, civ3::ui::governor_apply, governor_apply);
CIV3_NATIVE(thiscall, civ3::ui::governor_draw, governor_draw);
CIV3_NATIVE(thiscall, civ3::ui::governor_draw_tabs, governor_draw_tabs);
CIV3_NATIVE(thiscall, civ3::ui::governor_draw_labels, governor_draw_labels);
CIV3_NATIVE(thiscall, civ3::ui::governor_show_pickers, governor_show_pickers);
CIV3_NATIVE(thiscall, civ3::ui::governor_on_move, governor_on_move);
CIV3_NATIVE(thiscall, civ3::ui::governor_on_left, governor_on_left);
CIV3_NATIVE(thiscall, civ3::ui::governor_on_key, governor_on_key);
CIV3_NATIVE(thiscall, civ3::ui::governor_picker_open, governor_picker_open);
CIV3_NATIVE(thiscall, civ3::ui::governor_picker_chosen, governor_picker_chosen);
