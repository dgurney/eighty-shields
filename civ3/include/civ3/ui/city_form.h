// The city screen (C3X's City_Form): the form, the global object city_form,
// that shows a city, its tiles, citizens, production and improvements.
#pragma once

#include "civ3/guest/virtual.h"
#include "civ3/engine/animation.h"
#include "civ3/engine/flc.h"
#include "civ3/engine/pcx.h"
#include "civ3/game/city.h"
#include "civ3/net/message.h"
#include "civ3/net/mp_object.h"
#include "civ3/guest/override.h"
#include "civ3/guest/native.h"
#include "civ3/ui/list_box.h"
#include "civ3/ui/scroll_bar.h"
#include "civ3/guest/view.h"

namespace civ3 {

// The screen (constructor city_form_construct, 0x00416170), 0x9a08 bytes:
// a form, its controls and their art, its three lists and the production
// queue's window.
struct CityFormLayout {
	// The form, whose window's map of regions (Window::regions) is the
	// screen's map of the mouse's regions.
	embed<Form> form;                  // 0x0000, its vtable city_form_vtable, its surface's city_form_surface_vtable
	// The paths of the pictures of `City Screen` and of Text\labels.txt
	// (the 18th) as it read them last, whose art it reads anew where the
	// scenario resolves another (C3X's City_Screen_FileNames): the second
	// the background's.
	char paths[20][0x104];             // 0x0574
	// Set at the end of its start-up and cleared by its constructor; no code
	// of the exe reads it.
	uint8_t unknown_19c4;              // 0x19c4
	uint8_t list_shown;                // 0x19c5, the production list's being shown
	uint8_t pad0[0x19cc - 0x19c6];
	uint8_t queue_shown;               // 0x19cc, the production queue's being shown
	uint8_t open;                      // 0x19cd, set while it shows a city
	// Shift held as an order of the production list was chosen
	// (city_form_production_choose, 0x0041bee0): the order goes into the
	// queue at its chosen row instead of being the city's.
	uint8_t adding_to_queue;           // 0x19ce
	// The map's yields drawn over (a citizen's tile highlighted, or the
	// mouse over a tile of the city's area): drawn anew as the mouse leaves.
	uint8_t yields_dirty;              // 0x19cf, cleared as it opens
	// Cleared as it opens and as a unit's tip is hidden; no code of the exe
	// sets it to anything else or reads it.
	int32_t unknown_19d0;              // 0x19d0
	// The era of the shown city's owner (the screen player's without a
	// city) and its civilization's culture group, as the luxuries' art's
	// load (0x00425300) finds them, and those whose art it loaded last:
	// -1 from its start-up.
	int32_t era;                       // 0x19d4
	int32_t art_era;                   // 0x19d8
	int32_t culture_group;             // 0x19dc
	int32_t art_culture_group;         // 0x19e0
	int32_t opener;                    // 0x19e4, the opener's second argument [guess: what opened it]
	// The tile of the city's area the mouse is over (city_form_hover_tile,
	// 0x004205b0), whose worker's head it highlights; cleared as it opens.
	uint32_t hover_tile;               // 0x19e8
	uint32_t city;                     // 0x19ec, the city it shows
	// Its buttons, whose ids (Control::id) the button handler tells apart
	// (CityForm::ButtonId): the production's of a class of its own
	// (city_production_button_vtable), which draws the production's picture.
	embed<Button> production_button;   // 0x19f0
	embed<Button> city_view_button;    // 0x20c4
	embed<Button> close_button;        // 0x2798
	embed<Button> next_button;         // 0x2e6c
	embed<Button> previous_button;     // 0x3540
	embed<Button> hurry_button;        // 0x3c14
	embed<Button> draft_button;        // 0x42e8
	embed<Button> governor_button;     // 0x49bc
	embed<Button> resources_button;    // 0x5090, the strategic resources', past 8 of them
	// Cut from City Screen\background.pcx; its size places the screen's
	// parts around the screen's middle.
	embed<Sprite> background;          // 0x5764
	// The buttons' pictures (normal, under the mouse, pressed).
	embed<Sprite> hurry_pictures[3];   // 0x5790
	embed<Sprite> governor_pictures[3]; // 0x5814
	embed<Sprite> draft_pictures[3];   // 0x5898
	embed<Sprite> production_pictures[3]; // 0x591c
	embed<Sprite> citizens_head;       // 0x59a0, PopHead
	// A surface that only its constructor and destructor touch.
	embed<Surface> surface_59cc;       // 0x59cc
	// The icons, 25 in a row of City Screen\icons.pcx (CityForm::Icon).
	embed<Sprite> icons[25];           // 0x5c84
	embed<Sprite> large_icons[4];      // 0x60d0, of icons42
	embed<Sprite> sprite_6180;         // 0x6180, which only its constructor and destructor touch
	embed<Sprite> resources_pictures[3]; // 0x61ac
	// The pictures of the previous, the next, the City View's and the close
	// buttons, three each.
	embed<Sprite> previous_pictures[3]; // 0x6230
	embed<Sprite> next_pictures[3];    // 0x62b4
	embed<Sprite> city_view_pictures[3]; // 0x6338
	embed<Sprite> close_pictures[3];   // 0x63bc
	// The bars: the bottom bar and its alpha, the top bar and its alpha, the
	// queue's box (City Screen\queue_box), drawn into the production
	// queue's window, and the queue's bar.
	embed<Sprite> bottom_bar;          // 0x6440
	embed<Sprite> bottom_alpha;        // 0x646c
	embed<Sprite> top_bar;             // 0x6498
	embed<Sprite> top_alpha;           // 0x64c4
	embed<Sprite> queue_box;           // 0x64f0
	embed<Sprite> queue_bar;           // 0x651c
	// Arrays of sprites of the heap (new[], their count before them), which
	// the art's loads delete and make anew: the improvements' icons, a
	// building each (city_form_load_improvement_art, of its owner's era and
	// culture), small and large, and the luxuries' icons
	// (city_form_load_art), cells of 22 pixels.
	gaddr<Sprite> improvement_icons_small;  // 0x6548
	gaddr<Sprite> improvement_icons_large;  // 0x654c
	gaddr<Sprite> luxury_icons;             // 0x6550
	uint8_t pad1[0x6664 - 0x6554];
	// Sprites that only its constructor and destructor touch.
	embed<Sprite> sprite_6664;         // 0x6664
	embed<Sprite> sprite_6690;         // 0x6690
	// The boxes (left, top, right, bottom) of its parts, which its start-up
	// places around the screen's middle, and of its buttons, which its art's
	// load places.
	int32_t citizens_box[4];           // 0x66bc
	// The shields' (their heading, their icons, and the regions of the
	// waste and the net shields, its halves).
	int32_t shields_box[4];            // 0x66cc
	int32_t unknown_66dc[4];           // 0x66dc, of no height, which only its start-up writes
	int32_t surplus_box[4];            // 0x66ec
	int32_t eaten_box[4];              // 0x66fc
	// The commerce's (its heading), then the rows of the tax, the science
	// and the luxuries, the corruption's, and the stocks of food and
	// shields: the mouse's regions 4 to 9.
	int32_t commerce_box[4];           // 0x670c
	int32_t tax_box[4];                // 0x671c
	int32_t science_box[4];            // 0x672c
	int32_t luxury_box[4];             // 0x673c
	int32_t corruption_box[4];         // 0x674c
	int32_t food_box[4];               // 0x675c
	int32_t shields_stock_box[4];      // 0x676c
	// The buttons', which the art's load makes them at.
	int32_t production_box[4];         // 0x677c
	int32_t city_view_box[4];          // 0x678c
	int32_t unknown_679c[4];           // 0x679c, which no code of the exe reads or writes
	int32_t close_box[4];              // 0x67ac
	int32_t previous_box[4];           // 0x67bc
	int32_t next_box[4];               // 0x67cc
	int32_t draft_box[4];              // 0x67dc
	int32_t governor_box[4];           // 0x67ec
	int32_t resources_box[4];          // 0x67fc
	int32_t hurry_box[4];              // 0x680c
	// The improvements' (their heading), two only its start-up writes, the
	// culture's, the units' in the city, the pollution's, three more only its
	// start-up writes, the production queue's window's (which its start-up
	// makes it at) and the map's.
	int32_t improvements_box[4];       // 0x681c
	int32_t unknown_682c[4];           // 0x682c
	int32_t culture_box[4];            // 0x683c
	int32_t units_box[4];              // 0x684c
	int32_t pollution_box[4];          // 0x685c
	int32_t unknown_686c[4];           // 0x686c
	int32_t unknown_687c[4];           // 0x687c
	int32_t unknown_688c[4];           // 0x688c
	int32_t queue_window_box[4];       // 0x689c
	int32_t map_box[4];                // 0x68ac
	embed<ScrollBar> units_scroll_bar; // 0x68bc, of the units in the city
	// Its lists (TaggedListBox, each of a class of its own): the production
	// list of what the city can build, the production queue and the
	// improvements' list.
	embed<TaggedListBox> production_list; // 0x7c7c
	embed<TaggedListBox> queue_list;   // 0x8364
	embed<TaggedListBox> improvements_list; // 0x8a4c
	embed<Form> queue_window;          // 0x9134, the production queue's
	uint8_t pad2[0x96ac - 0x96a8];
	// The units in the city: the first of their rows shown (cleared as it
	// opens, scrolled by the wheel and the scroll bar), and the rows past
	// those shown, which the draw sets.
	int32_t first_unit_row;            // 0x96ac
	int32_t units_rows;                // 0x96b0
	// The mouse's: a unit's tip shown, the citizens to be drawn anew, the
	// citizen it was over (-1 for none), the unit's row it was over (-1 for
	// none), the region of the screen it is over (-1 for none) and the
	// cursor set (the preferences' 0x80000's).
	uint8_t tip_shown;                 // 0x96b4
	uint8_t citizens_due;              // 0x96b5
	uint8_t pad3[0x96b8 - 0x96b6];
	int32_t hover_citizen;             // 0x96b8
	int32_t hover_unit_row;            // 0x96bc
	int32_t hover_region;              // 0x96c0
	uint8_t cursor_set;                // 0x96c4
	uint8_t pad4[0x96c8 - 0x96c5];
	embed<Animation> unit_animation;   // 0x96c8, of the unit it builds
	// Text\labels.txt's lines (blocks of the heap): the screen's labels, the
	// city's name's, the culture's, the queue's and the garrison's sections,
	// and a copy of a line.
	uint32_t section_labels[19];       // 0x9850, CityForm::Label
	uint32_t city_name_texts[3];       // 0x989c
	uint32_t culture_texts[2];         // 0x98a8
	uint32_t queue_texts[3];           // 0x98b0, its title, its title with Shift, and its empty row
	uint32_t garrison_texts[5];        // 0x98bc, the units' heading, then their menu's commands
	uint32_t line_copy;                // 0x98d0
	uint8_t pad5[0x99d8 - 0x98d4];
	int32_t unknown_99d8;              // 0x99d8, -1 as the mouse's cursor is put back; no code of the exe reads it
	embed<Sprite> queue_base;          // 0x99dc, City Screen\queuebase.pcx
};
static_assert(offsetof(CityFormLayout, paths) == 0x574);
static_assert(offsetof(CityFormLayout, unknown_19c4) == 0x19c4);
static_assert(offsetof(CityFormLayout, list_shown) == 0x19c5);
static_assert(offsetof(CityFormLayout, queue_shown) == 0x19cc);
static_assert(offsetof(CityFormLayout, open) == 0x19cd);
static_assert(offsetof(CityFormLayout, adding_to_queue) == 0x19ce);
static_assert(offsetof(CityFormLayout, yields_dirty) == 0x19cf);
static_assert(offsetof(CityFormLayout, unknown_19d0) == 0x19d0);
static_assert(offsetof(CityFormLayout, era) == 0x19d4);
static_assert(offsetof(CityFormLayout, art_era) == 0x19d8);
static_assert(offsetof(CityFormLayout, culture_group) == 0x19dc);
static_assert(offsetof(CityFormLayout, art_culture_group) == 0x19e0);
static_assert(offsetof(CityFormLayout, opener) == 0x19e4);
static_assert(offsetof(CityFormLayout, hover_tile) == 0x19e8);
static_assert(offsetof(CityFormLayout, city) == 0x19ec);
static_assert(offsetof(CityFormLayout, production_button) == 0x19f0);
static_assert(offsetof(CityFormLayout, city_view_button) == 0x20c4);
static_assert(offsetof(CityFormLayout, close_button) == 0x2798);
static_assert(offsetof(CityFormLayout, next_button) == 0x2e6c);
static_assert(offsetof(CityFormLayout, previous_button) == 0x3540);
static_assert(offsetof(CityFormLayout, hurry_button) == 0x3c14);
static_assert(offsetof(CityFormLayout, draft_button) == 0x42e8);
static_assert(offsetof(CityFormLayout, governor_button) == 0x49bc);
static_assert(offsetof(CityFormLayout, resources_button) == 0x5090);
static_assert(offsetof(CityFormLayout, background) == 0x5764);
static_assert(offsetof(CityFormLayout, hurry_pictures) == 0x5790);
static_assert(offsetof(CityFormLayout, governor_pictures) == 0x5814);
static_assert(offsetof(CityFormLayout, draft_pictures) == 0x5898);
static_assert(offsetof(CityFormLayout, production_pictures) == 0x591c);
static_assert(offsetof(CityFormLayout, citizens_head) == 0x59a0);
static_assert(offsetof(CityFormLayout, surface_59cc) == 0x59cc);
static_assert(offsetof(CityFormLayout, icons) == 0x5c84);
static_assert(offsetof(CityFormLayout, large_icons) == 0x60d0);
static_assert(offsetof(CityFormLayout, sprite_6180) == 0x6180);
static_assert(offsetof(CityFormLayout, resources_pictures) == 0x61ac);
static_assert(offsetof(CityFormLayout, previous_pictures) == 0x6230);
static_assert(offsetof(CityFormLayout, next_pictures) == 0x62b4);
static_assert(offsetof(CityFormLayout, city_view_pictures) == 0x6338);
static_assert(offsetof(CityFormLayout, close_pictures) == 0x63bc);
static_assert(offsetof(CityFormLayout, bottom_bar) == 0x6440);
static_assert(offsetof(CityFormLayout, bottom_alpha) == 0x646c);
static_assert(offsetof(CityFormLayout, top_bar) == 0x6498);
static_assert(offsetof(CityFormLayout, top_alpha) == 0x64c4);
static_assert(offsetof(CityFormLayout, queue_box) == 0x64f0);
static_assert(offsetof(CityFormLayout, queue_bar) == 0x651c);
static_assert(offsetof(CityFormLayout, improvement_icons_small) == 0x6548);
static_assert(offsetof(CityFormLayout, improvement_icons_large) == 0x654c);
static_assert(offsetof(CityFormLayout, luxury_icons) == 0x6550);
static_assert(offsetof(CityFormLayout, sprite_6664) == 0x6664);
static_assert(offsetof(CityFormLayout, sprite_6690) == 0x6690);
static_assert(offsetof(CityFormLayout, citizens_box) == 0x66bc);
static_assert(offsetof(CityFormLayout, shields_box) == 0x66cc);
static_assert(offsetof(CityFormLayout, unknown_66dc) == 0x66dc);
static_assert(offsetof(CityFormLayout, surplus_box) == 0x66ec);
static_assert(offsetof(CityFormLayout, eaten_box) == 0x66fc);
static_assert(offsetof(CityFormLayout, commerce_box) == 0x670c);
static_assert(offsetof(CityFormLayout, tax_box) == 0x671c);
static_assert(offsetof(CityFormLayout, science_box) == 0x672c);
static_assert(offsetof(CityFormLayout, luxury_box) == 0x673c);
static_assert(offsetof(CityFormLayout, corruption_box) == 0x674c);
static_assert(offsetof(CityFormLayout, food_box) == 0x675c);
static_assert(offsetof(CityFormLayout, shields_stock_box) == 0x676c);
static_assert(offsetof(CityFormLayout, production_box) == 0x677c);
static_assert(offsetof(CityFormLayout, city_view_box) == 0x678c);
static_assert(offsetof(CityFormLayout, unknown_679c) == 0x679c);
static_assert(offsetof(CityFormLayout, close_box) == 0x67ac);
static_assert(offsetof(CityFormLayout, previous_box) == 0x67bc);
static_assert(offsetof(CityFormLayout, next_box) == 0x67cc);
static_assert(offsetof(CityFormLayout, draft_box) == 0x67dc);
static_assert(offsetof(CityFormLayout, governor_box) == 0x67ec);
static_assert(offsetof(CityFormLayout, resources_box) == 0x67fc);
static_assert(offsetof(CityFormLayout, hurry_box) == 0x680c);
static_assert(offsetof(CityFormLayout, improvements_box) == 0x681c);
static_assert(offsetof(CityFormLayout, unknown_682c) == 0x682c);
static_assert(offsetof(CityFormLayout, culture_box) == 0x683c);
static_assert(offsetof(CityFormLayout, units_box) == 0x684c);
static_assert(offsetof(CityFormLayout, pollution_box) == 0x685c);
static_assert(offsetof(CityFormLayout, unknown_686c) == 0x686c);
static_assert(offsetof(CityFormLayout, unknown_687c) == 0x687c);
static_assert(offsetof(CityFormLayout, unknown_688c) == 0x688c);
static_assert(offsetof(CityFormLayout, queue_window_box) == 0x689c);
static_assert(offsetof(CityFormLayout, map_box) == 0x68ac);
static_assert(offsetof(CityFormLayout, units_scroll_bar) == 0x68bc);
static_assert(offsetof(CityFormLayout, production_list) == 0x7c7c);
static_assert(offsetof(CityFormLayout, queue_list) == 0x8364);
static_assert(offsetof(CityFormLayout, improvements_list) == 0x8a4c);
static_assert(offsetof(CityFormLayout, queue_window) == 0x9134);
static_assert(offsetof(CityFormLayout, first_unit_row) == 0x96ac);
static_assert(offsetof(CityFormLayout, units_rows) == 0x96b0);
static_assert(offsetof(CityFormLayout, tip_shown) == 0x96b4);
static_assert(offsetof(CityFormLayout, citizens_due) == 0x96b5);
static_assert(offsetof(CityFormLayout, hover_citizen) == 0x96b8);
static_assert(offsetof(CityFormLayout, hover_unit_row) == 0x96bc);
static_assert(offsetof(CityFormLayout, hover_region) == 0x96c0);
static_assert(offsetof(CityFormLayout, cursor_set) == 0x96c4);
static_assert(offsetof(CityFormLayout, unit_animation) == 0x96c8);
static_assert(offsetof(CityFormLayout, section_labels) == 0x9850);
static_assert(offsetof(CityFormLayout, city_name_texts) == 0x989c);
static_assert(offsetof(CityFormLayout, culture_texts) == 0x98a8);
static_assert(offsetof(CityFormLayout, queue_texts) == 0x98b0);
static_assert(offsetof(CityFormLayout, garrison_texts) == 0x98bc);
static_assert(offsetof(CityFormLayout, line_copy) == 0x98d0);
static_assert(offsetof(CityFormLayout, unknown_99d8) == 0x99d8);
static_assert(offsetof(CityFormLayout, queue_base) == 0x99dc);
static_assert(sizeof(CityFormLayout) == 0x9a08);

struct CityForm : View<CityForm, CityFormLayout> {
	using View::View;
	CIV3_FIELDS(form, paths, unknown_19c4, list_shown, queue_shown, open, adding_to_queue, yields_dirty, unknown_19d0,
	            era, art_era, culture_group, art_culture_group, opener, hover_tile, city, production_button,
	            city_view_button, close_button, next_button, previous_button, hurry_button, draft_button,
	            governor_button, resources_button, background, hurry_pictures, governor_pictures, draft_pictures,
	            production_pictures, citizens_head, surface_59cc, icons,
	            large_icons, sprite_6180, resources_pictures, previous_pictures, next_pictures, city_view_pictures,
	            close_pictures, bottom_bar, bottom_alpha, top_bar, top_alpha, queue_box, queue_bar, improvement_icons_small,
	            improvement_icons_large, luxury_icons,
	            sprite_6664, sprite_6690, citizens_box, shields_box, unknown_66dc, surplus_box, eaten_box,
	            commerce_box, tax_box, science_box, luxury_box, corruption_box, food_box, shields_stock_box,
	            production_box, city_view_box, unknown_679c, close_box, previous_box, next_box, draft_box,
	            governor_box, resources_box, hurry_box, improvements_box, unknown_682c, culture_box, units_box,
	            pollution_box, unknown_686c, unknown_687c, unknown_688c, queue_window_box, map_box,
	            units_scroll_bar, production_list, queue_list, improvements_list, queue_window, first_unit_row,
	            units_rows, tip_shown, citizens_due, hover_citizen, hover_unit_row, hover_region, cursor_set,
	            unit_animation, section_labels, city_name_texts, culture_texts, queue_texts, garrison_texts,
	            line_copy, unknown_99d8, queue_base)

	static constexpr uint32_t size = 0x9a08;

	// The pictures that `paths` keeps the paths of, by their index there
	// (city_form_load_art): City Screen's icons42, background, draft, bottom
	// bar and its alpha, top bar and its alpha, govern, hurry, icons,
	// luxuries, PopHead, buttons, prod, queue bar, queuebase and queue box,
	// Text\labels.txt, and xandview twice: for the City View's and the close
	// buttons, and for the strategic resources' button.
	enum Path : uint32_t {
		icons42_path = 0, background_path = 1, draft_path = 2, bottom_bar_path = 3, bottom_alpha_path = 4,
		top_bar_path = 5, top_alpha_path = 6, govern_path = 7, hurry_path = 8, icons_path = 9, luxuries_path = 10,
		pophead_path = 11, buttons_path = 12, prod_path = 13, queue_bar_path = 14, queuebase_path = 15,
		queue_box_path = 16, labels_path = 17, xandview_path = 18, resources_path = 19,
	};

	// Its icons (icons), by what the screen draws them for: the sign of the
	// science's row, the commerce, the corruption, the shields, the food of
	// the surplus and the food eaten, the stocks' empty shields and food and
	// the food a starving city loses, the pollution, and the signs of the
	// luxuries' and the tax's rows.
	enum Icon : uint32_t {
		science_icon = 1,
		commerce_icon = 2,
		corruption_icon = 3,
		shield_icon = 4,
		food_icon = 6,
		food_eaten_icon = 7,
		empty_shield_icon = 8,
		empty_food_icon = 9,
		lost_food_icon = 10,
		pollution_icon = 11,
		luxury_icon = 12,
		tax_icon = 24,
	};

	// The buttons' ids, which the button handler (city_form_button)
	// is told.
	enum ButtonId : int32_t {
		production_id = 0x21e,
		city_view_id = 0x21f,
		close_id = 0x221,
		next_id = 0x222,
		previous_id = 0x223,
		hurry_id = 0x224,
		draft_id = 0x225,
		governor_id = 0x226,
		resources_id = 0x227,
	};

	// Its section's labels (section_labels) that the code reads by their
	// place: the strategic resources' popup's title, the luxuries' heading,
	// and the texts of the
	// production's turns, before the count and after it for one turn and
	// for more.
	enum Label : uint32_t {
		resources_label = 0,
		improvements_label = 1,
		production_label = 2,
		food_label = 3,
		commerce_label = 4,
		luxuries_label = 5,
		culture_label = 6,
		pollution_label = 7,
		per_turn_label = 8,      // after each heading's number and the culture's
		growth_label = 9,        // before the turns to grow
		turns_before_label = 10,
		turn_label = 11,
		turns_label = 12,
		percent_label = 13,      // after each rate, in tenths times ten
		granary_label = 16,      // the food kept as the city grows, over the stock's line
		starving_label = 17,     // in place of the turns to grow, where the food falls short
		stagnant_label = 18,     // where the food is just enough
	};

	// The vtable's slots of its own that the hand-written code calls (the
	// window's are Window::Slot): the change of the units' scroll bar
	// (city_form_units_scroll, with its id and position).
	enum Slot : uint32_t {
		scroll_units_slot = 0xe8,
	};

	Window window() const { return form().window(); }
	CIV3_VIRTUAL(scroll_units, scroll_units_slot, void(int32_t, int32_t))
};

// The network's messages that the screen sends (mp_message_make's head,
// then their fields): a tile of the city's worked or not, an improvement
// sold and the queue emptied.
struct MpWorkTileLayout {
	uint8_t head[0x30];                // 0x00
	uint32_t owner;                    // 0x30, the city's
	int32_t index;                     // 0x34, the tile's among the city's 21
	int32_t city;                      // 0x38, its id
};
static_assert(offsetof(MpWorkTileLayout, owner) == 0x30);
static_assert(offsetof(MpWorkTileLayout, index) == 0x34);
static_assert(offsetof(MpWorkTileLayout, city) == 0x38);
static_assert(sizeof(MpWorkTileLayout) == 0x3c);

struct MpWorkTile : View<MpWorkTile, MpWorkTileLayout> {
	using View::View;
	CIV3_FIELDS(owner, index, city)
	static constexpr net::MessageKind kind = net::MessageKind::work_tile;
};

struct MpSellImprovementLayout {
	uint8_t head[0x30];                // 0x00
	int32_t city;                      // 0x30, its id
	int32_t building;                  // 0x34
	uint8_t flag;                      // 0x38, its sender's last argument
	uint8_t pad0[3];
};
static_assert(offsetof(MpSellImprovementLayout, city) == 0x30);
static_assert(offsetof(MpSellImprovementLayout, building) == 0x34);
static_assert(offsetof(MpSellImprovementLayout, flag) == 0x38);
static_assert(sizeof(MpSellImprovementLayout) == 0x3c);

struct MpSellImprovement : View<MpSellImprovement, MpSellImprovementLayout> {
	using View::View;
	CIV3_FIELDS(city, building, flag)
	static constexpr net::MessageKind kind = net::MessageKind::sell_improvement;
};

struct MpClearQueueLayout {
	uint8_t head[0x30];                // 0x00
	int32_t city;                      // 0x30, its id
};
static_assert(offsetof(MpClearQueueLayout, city) == 0x30);
static_assert(sizeof(MpClearQueueLayout) == 0x34);

struct MpClearQueue : View<MpClearQueue, MpClearQueueLayout> {
	using View::View;
	CIV3_FIELDS(city)
	static constexpr net::MessageKind kind = net::MessageKind::clear_queue;
};

// The luxuries the city screen draws, a static std::vector of {good,
// icon} pairs (luxury_list, which the C runtime's initialiser 0x0041c7d0
// constructs): the vector's allocator byte, then its first, last and end.
struct LuxuryEntryLayout {
	int32_t good;                      // 0x0, a GOOD record's index, -1 for a reset one
	int32_t icon;                      // 0x4, its icon (biq::Resource::icon), 1000 for a reset one
};
static_assert(sizeof(LuxuryEntryLayout) == 8);

struct LuxuryEntry : View<LuxuryEntry, LuxuryEntryLayout> {
	using View::View;
	CIV3_FIELDS(good, icon)
};

struct LuxuryListLayout {
	uint8_t allocator;                 // 0x0
	uint8_t pad0[3];
	gaddr<LuxuryEntry> first;          // 0x4
	gaddr<LuxuryEntry> last;           // 0x8
	gaddr<LuxuryEntry> end;            // 0xc
};
static_assert(offsetof(LuxuryListLayout, first) == 0x4);
static_assert(offsetof(LuxuryListLayout, last) == 0x8);
static_assert(sizeof(LuxuryListLayout) == 0x10);

struct LuxuryList : View<LuxuryList, LuxuryListLayout> {
	using View::View;
	CIV3_FIELDS(allocator, first, last, end)

	// Its size, as the vector's inlines it: none without storage.
	int32_t size() const { return first().get() ? static_cast<int32_t>(last().get() - first().get()) >> 3 : 0; }
};

CIV3_GLOBAL(the_city_form, city_form, CityForm);
CIV3_GLOBAL(city_form_shift_held, city_form_shift_held, uint8_t);

CIV3_GLOBAL(city_form_kept_log, city_form_kept_log, uint8_t);
CIV3_GLOBAL(city_form_kept_zoom, city_form_kept_zoom, uint8_t);
CIV3_GLOBAL(city_form_kept_domestic_advisor, city_form_kept_domestic_advisor, uint8_t);
CIV3_GLOBAL(city_form_kept_military_advisor, city_form_kept_military_advisor, uint8_t);
CIV3_GLOBAL(map_city_shown, map_city_shown, gaddr<City>);
CIV3_GLOBAL(the_luxury_list, luxury_list, LuxuryList);
CIV3_GLOBAL(worked_elsewhere_marker, worked_elsewhere_sprite, Sprite);
CIV3_GLOBAL(building_icons, building_icons, gaddr<Sprite>);

namespace ui {

uint32_t city_production_button_right_click(rc::Cpu& c, Button button, uint32_t x, uint32_t y);
uint32_t city_form_production_choose(rc::Cpu& c, int32_t id);
biq::IntVector luxury_list_construct(rc::Cpu& c, biq::IntVector v);
uint32_t luxury_list_reset(rc::Cpu& c, biq::IntVector v, uint32_t count);

uint32_t city_form_surface_delete(rc::Cpu& c, uint32_t surface, uint32_t flags);
uint32_t city_production_button_delete(rc::Cpu& c, Button self, uint32_t flags);
uint32_t city_production_button_part_delete(rc::Cpu& c, uint32_t surface, uint32_t flags);
uint32_t scroll_bar_delete(rc::Cpu& c, ScrollBar self, uint32_t flags);
uint32_t scroll_bar_part_delete(rc::Cpu& c, uint32_t surface, uint32_t flags);
uint32_t city_list_delete(rc::Cpu& c, uint32_t base, uint32_t flags);
uint32_t city_list_surface_delete(rc::Cpu& c, uint32_t base, uint32_t flags);
uint32_t city_list_part_delete(rc::Cpu& c, uint32_t base, uint32_t flags);
uint32_t tagged_list_box_slot_1c(rc::Cpu& c, uint32_t base, uint32_t attach);
uint32_t tagged_list_box_slot_64(rc::Cpu& c, uint32_t base, int32_t delta, uint32_t keys, uint32_t position);
uint32_t tagged_list_box_slot_6c(rc::Cpu& c, uint32_t base, uint32_t x, uint32_t y);
uint32_t tagged_list_box_slot_70(rc::Cpu& c, uint32_t base, uint32_t x, uint32_t y);
uint32_t tagged_list_box_slot_74(rc::Cpu& c, uint32_t base, uint32_t x, uint32_t y);
uint32_t tagged_list_box_slot_78(rc::Cpu& c, uint32_t base, uint32_t x, uint32_t y);
uint32_t tagged_list_box_slot_98(rc::Cpu& c, uint32_t base, uint32_t row, uint32_t value);
uint32_t tagged_list_box_slot_9c(rc::Cpu& c, uint32_t base, uint32_t first, uint32_t second);
uint32_t tagged_list_box_slot_e4(rc::Cpu& c, uint32_t base, uint32_t first, uint32_t second);
uint32_t tagged_list_box_slot_e8(rc::Cpu& c, uint32_t base, int32_t direction, int32_t count);
uint32_t tagged_list_box_slot_f0(rc::Cpu& c, uint32_t, uint32_t focused);
uint32_t tagged_list_box_part_attach(rc::Cpu& c, uint32_t base, uint32_t parent, int32_t x, int32_t y, uint32_t flags);
uint32_t tagged_list_box_key_down(rc::Cpu& c, uint32_t base, uint32_t key);
uint32_t improvements_list_slot_74(rc::Cpu& c, uint32_t base, uint32_t x, uint32_t y);
uint32_t improvements_list_slot_80(rc::Cpu& c, uint32_t base, uint32_t x, uint32_t y);
uint32_t improvements_list_slot_84(rc::Cpu& c, uint32_t base, uint32_t x, uint32_t y);

uint32_t city_list_draw_row(rc::Cpu& c, TaggedListBox list, int32_t row);
uint32_t city_production_button_draw(rc::Cpu& c, Button self);
uint32_t city_list_right_press(rc::Cpu& c, uint32_t form_base, int32_t x, int32_t y);

// The city cursor is entry 13 of the art and hotspot arrays
// (the city_cursor symbols in overrides.toml).
inline constexpr uint32_t city_cursor_index = 13;

// The palette of a player's colour scheme (Player::colour).
CIV3_GLOBAL(player_palette_schemes, player_palettes, gaddr<Palette>[32]);
inline Palette player_palette(const rc::Cpu& c, int32_t scheme) {
	return *player_palette_schemes(c)[static_cast<uint32_t>(scheme)];
}

// A unit's icon in a player's colours: the first 0x40 colours of `palette`
// copied into `colours` (a buffer of the caller's frame, three bytes a
// colour) where it has a jgl palette, then into the icon's palette where
// there is an icon with a jgl sprite. The calls go `depth` below c.esp.
inline void recolour_icon(rc::Cpu& c, uint32_t depth, Palette palette, Sprite icon, uint32_t colours) {
	constexpr uint32_t first = 0, count = 0x40;
	if (const JglPalette source = drawing_palette(c, palette)) source.get_entries_at(c, depth, colours, first, count);
	if (!icon) return;
	if (const JglSprite sprite = drawing_sprite(c, icon)) {
		const JglPalette target(c, sprite.palette_at(c, depth).addr);
		target.set_entries_at(c, depth, gaddr<const uint8_t>(colours), first, count);
	}
}

// The unit's animation of its owner's era that the screen shows while the
// city builds the unit, as the screen's methods inline its load.
void load_unit_animation(rc::Cpu& c, CityForm self);

// The animation of the unit type `type` of the shown city's owner's era
// loaded into the screen's (0x00424950, which the network's change of the
// city's order calls), and whether it loaded (Animation::holds_art).
bool city_form_load_unit_art(rc::Cpu& c, CityForm self, int32_t type);

// The shown city's citizens drawn in the screen's box of them
// (0x00424920, which the tutorial's steps call).
void city_form_draw_citizens(rc::Cpu& c, CityForm self);

// The citizens' box laid out (0x00425730, C3X's City_Form
// citizen box's): a head for each citizen up to 16 (one without a city),
// centred on the screen's middle 0x200 pixels from the background's left.
void city_form_center(rc::Cpu& c, CityForm self);

// The production queue's list closed where it is shown (0x0041df90), and
// the screen refreshed.
void city_form_close_queue(rc::Cpu& c, CityForm self);

// The production list closed where it is shown (0x0041d9b0): its values
// freed, its rows cleared, and the queue's list closed with it where that
// is shown, the screen refreshed then.
void city_form_close_production(rc::Cpu& c, CityForm self);

// The screen closed (0x00421b20) where it is open: the map's zoom as it
// found it, the map centred on the city, the production queue's window,
// list and queue closed, the citizens' box laid out for no city, the main
// screen centred, refreshed and put on the screen, the turn's panels and
// the main GUI shown again where the message log was, and the key that
// closed it to an advisor (the opener, F1 to F6) posted to the game's
// window.
void city_form_close(rc::Cpu& c, CityForm self);

// The next and the previous city of the shown one's owner (0x0041bae0,
// 0x0041bce0), by the city list's slots round from the shown one's, where
// the list holds more than one city: the production list and queue closed,
// the citizens' box laid out for it, the map centred two tiles above it,
// the unit it builds loaded, its citizens drawn, the draft button shown
// where it can draft, and the screen refreshed.
void city_form_next_city(rc::Cpu& c, CityForm self);
void city_form_previous_city(rc::Cpu& c, CityForm self);

// An order put into the city's production queue at `row`, or with `add` 0
// the row's taken off (0x0041c170): in a network game sent to the host
// with the queue's chosen row; else the queue's list closed and its box
// drawn, an improvement the city has queued or builds left as it is, the
// city's queue changed (city_queue_set), its chosen row the next after the
// list's where one was added, and the queue and the production list
// filled and laid out anew.
void city_form_queue_set(rc::Cpu& c, CityForm self, int32_t type, int32_t id, int32_t row, uint32_t add);

// The production queue's change shown (0x0041c2d0), which the network's
// message of it gives (0x00477500), where the screen is shown or it is no
// network game: as city_form_queue_set shows its own, the city's chosen
// row the next after `row` where one was added (in a network game also
// for an improvement).
void city_form_queue_changed(rc::Cpu& c, CityForm self, int32_t type, int32_t id, uint32_t add, int32_t row);

// The production list laid out again below the queue in the queue's window
// (0x0041c400), as the queue's rows changed: its window closed, the queue's
// box and title drawn (red with Shift held), the list resized to what the
// queue leaves, attached again beside it and opened, the window refreshed,
// its bar drawn and the window presented.
void city_form_lay_out_production(rc::Cpu& c, CityForm self);

// An order of the production list chosen (0x0041bee0; the list's
// on_select, city_form_production_choose, calls it with the global): with
// Shift, or while one is being added, into the queue at its chosen row;
// else, but for an improvement the city has queued or builds, the city's
// production (sent to the host in a network game).
void city_form_choose_order(rc::Cpu& c, CityForm self, int32_t id);

// The screen after the shown city drafted (0x0041bab0, which city_draft
// calls): the draft button hidden where the city can draft no more, and the
// screen refreshed.
void city_form_after_draft(rc::Cpu& c, CityForm self);

// The citizen's place among the heads the city's draw lays out
// (0x0041f270), by mood and in each in the citizens' order, a place apart
// between moods that have any; -1 where it is none of the city's.
int32_t city_form_citizen_place(rc::Cpu& c, CityForm self, Citizen citizen);

// The tip of the citizen under (x, y) in the citizens' box (0x0041f030),
// where it is another than the one shown or `again`: for an unhappy one
// with `popup`, first a popup of the causes of the city's unhappiness by
// their shares; then its tip set, copied and shown over the box at x, and
// it kept as the one shown. Off a citizen, the tip shown hidden.
void city_form_citizen_tip(rc::Cpu& c, CityForm self, int32_t x, int32_t y, bool popup, bool again);

// The yields of the `n`th tile of the city's area at (x, y) highlighted
// (0x00420860): a tile of another city's area marked as worked elsewhere;
// the tile highlighted before given back its yields, unless it is this
// one; and the tile's yields drawn and the screen presented where it is of
// the city's area. Whether it is this tile or of the city's area.
bool city_form_draw_highlighted_yields(rc::Cpu& c, CityForm self, int32_t x, int32_t y, int32_t n);

// The mouse over a tile on the map (0x004205b0), for the player's city (or
// another's with the debug bits' 8): a tile of the city's 21 that a citizen
// works has its yields highlighted, the citizens are drawn again with the
// worker's head highlighted, and for the player's city (or another's with
// the debug bits' 4 outside a network game) the mouse's region becomes the
// worker's, with the sound. Whether it was such a tile.
bool city_form_hover_tile(rc::Cpu& c, CityForm self, int32_t x, int32_t y);

// The row of the units in the city under (x, y) (0x00420ae0), of 0x20
// pixels each from the units' box's left, of the units of the city's tile,
// or -1.
int32_t city_form_unit_row_at(rc::Cpu& c, CityForm self, int32_t x, int32_t y);

// The production list's rows' values made anew (0x00425060) for the shown
// city (city_form_city): an improvement's 1 where the city cannot build it
// yet or has it queued or builds it, else 0 (0 for each with Shift held);
// then the list refreshed.
void city_form_list_refresh(rc::Cpu& c, TaggedListBox self);

// A list's rows cleared and its part placed at `rect` (0x004256c0), with
// the bounds' `flag`.
void tagged_list_box_set_rect(rc::Cpu& c, TaggedListBox self, gaddr<void> rect, uint32_t flag);

// An improvement's icon on the screen (0x004256f0), small or `large`, the
// improvements' art read first where it is missing or of another era or
// culture.
Sprite city_form_building_icon(rc::Cpu& c, CityForm self, int32_t building, bool large);

// The improvements' icons read (0x00425300) where the screen has none or
// its city's owner (the screen player's without a city) is of another era
// or culture group than they were read for: art\city screen\buildings-small
// and buildings-large cut into an array each, a building's of the column of
// its art's kind (the first, its owner's era's or its culture group's) and
// its art's row.
void city_form_load_improvement_art(rc::Cpu& c, CityForm self);

// The improvements' list's text of a row (0x00421190, ListBox::unknown_50,
// cdecl): its text in the upper half of the row's box, right of the
// improvement's icon (the icons read first). 1.
uint32_t city_form_draw_improvement_text(rc::Cpu& c, uint32_t form, int32_t id, int32_t row, UiRect box,
                                         gaddr<const char> text);

// The improvements' list filled and shown (0x00421cb0) in its box below its
// heading: a row of each improvement the city has, the plain ones, those of
// the capitalization's kind, the wonders, the small wonders and the
// spaceship's parts, with their icons drawn by the list's callbacks.
void city_form_fill_improvements(rc::Cpu& c, CityForm self);

// A stock drawn (0x0041dfd0), of the food (`kind` 6, CityForm::food_icon)
// or the shields (4, shield_icon): a grid of `cols` by `rows` of the kind's
// icons in `box`, squeezed to fit it or centred across it: the `amount`'s,
// then the empty ones; without a `mark` (-1) a starving city's food beyond
// what it keeps lost; with one, `mark` icons in all.
void city_form_draw_stock(rc::Cpu& c, CityForm self, int32_t kind, UiRect box, int32_t cols, int32_t rows, int32_t amount,
                          int32_t mark);

// The screen's header (0x004191c0) from (x, y): the city's name across the
// screen and its founding's date under it; at the right its owner's
// treasury and the city's people (ten thousand of each of its sizes and its
// food's share of the next, with commas between the thousands), and at the
// far right the owner's government and the date, raised.
void city_form_draw_header(rc::Cpu& c, CityForm self, int32_t x, int32_t y);

// A luxury's entry (0x0041cd60): the good and its icon.
void luxury_entry_set(rc::Cpu& c, LuxuryEntry self, int32_t good);

// The luxuries sorted by their icons (0x00425cf0): a bubble sort, passes
// until one swaps none. The original checks each index it reads against the
// size (vector::at), which the passes keep in range.
void luxury_list_sort(rc::Cpu& c, LuxuryList self);

// The screen's luxuries (0x0041c920) under their heading: of each luxury the
// city has, in the order of their icons, its icon and its owner's spare
// copies plus one, and the happy faces it gives: with a marketplace those of
// the marketplace's table for each in turn (marketplace_luxury_faces, up to
// eleven), squeezed into the row; else one.
void city_form_draw_luxuries(rc::Cpu& c, CityForm self);

// The unit the city builds drawn onto `surface` (0x004249d0; the first two
// arguments are not read) where its animation is loaded: its animation
// advanced; the six planes (types 41 to 46) as their sprites with their
// shadows in the owner's colours, but in a game of the setup's kind 2; else
// the animation's frame in the owner's colours, centred.
void city_form_draw_unit_art(rc::Cpu& c, CityForm self, uint32_t unused, uint32_t unused2, uint32_t surface, int32_t type);

// An order's row text (0x00424c50), which the production list's fill and
// refresh add (`type` City::OrderType, `id` its record's index): a unit's
// name, two spaces, its attack, its bombard strength in parentheses where it
// has one, its defence and its moves under the shown city's owner in roads'
// steps, dot-separated; an improvement's name. Then, where the city would
// build it in fewer turns than `turns_never`, a bar, the turns and the
// screen's "turn" or "turns". A copy of it on the heap (malloc), or 0 where
// it is empty; temp_str holds it.
uint32_t city_form_order_text(rc::Cpu& c, CityForm self, int32_t id, int32_t use_stored, int32_t type);

// The production's picture on `form` (0x004228a0, the production button):
// an improvement's large icon centred (the improvements' art read first),
// or the unit's art.
void city_form_draw_production_art(rc::Cpu& c, CityForm self, int32_t type, int32_t id, uint32_t form);

// The screen redrawn (0x0041c0b0): its production list filled
// anew and, where the city builds a unit, the unit's animation of its
// owner's era loaded.
void city_form_refresh(rc::Cpu& c, CityForm self);

// The yields of the city's tiles drawn on the map of the screen
// (0x00420c40, C3X's City_Form_draw_yields_on_worked_tiles):
// of each of the 21 tiles around it on the map that its owner has explored
// and that is in its owner's territory, those of its area by the map's
// yields' drawing, those of another city's area marked.
void city_form_draw_yields(rc::Cpu& c, CityForm self);

// The border of the city's area on the map of the screen (0x00420f20,
// C3X's City_Form_draw_border_around_workable_tiles): of each
// of the 21 tiles around it on the map in its owner's territory, a white
// line toward each diagonal neighbour on the map that the city does not
// control (one off its 21 tiles, or one that controls_tile denies).
void city_form_draw_border(rc::Cpu& c, CityForm self);

// The food's icons (0x004229f0, C3X's
// City_Form_draw_food_income_icons): a food for each the city eats, from
// the left of its box, and one for each of its surplus, from the right of
// the surplus's box, each centred on its box's height and squeezed
// together where they would overflow the box.
void city_form_draw_food(rc::Cpu& c, CityForm self);

// An improvement's row of the screen's list of them (0x00421240,
// C3X's draw_improv_icons_on_city_screen), the list's callback
// that draws an item (cdecl; `unused` is not read): where the screen is
// shown, its icon at (x, y), then four groups of small icons, each a
// quarter of what the list's width leaves beside the icon and squeezed to
// fit it: the gold it costs the shown city a turn, its tourism [guess]
// (from where the first group ended), the culture it earns its owner, and,
// for a building of characteristic 4 that its owner's government allows
// and that is not obsolete, its happy faces, doubled by a wonder.
void city_form_draw_improvement_icons(rc::Cpu& c, uint32_t list, int32_t building, uint32_t unused, int32_t x,
                                      int32_t y);

struct CityProductionTextLayout {
	char order[0x100];
	char turns[0x100];
};
static_assert(offsetof(CityProductionTextLayout, turns) == 0x100);
static_assert(sizeof(CityProductionTextLayout) == 0x200);

struct CityProductionText : View<CityProductionText, CityProductionTextLayout> {
	using View::View;
	CIV3_FIELDS(order, turns)
};

// The production's two lines (0x0041b4c0, C3X's
// City_Form_print_production_info) into `out` (two of 0x100 bytes): what
// the city builds, its name (asking its owner the cost of it first), and
// the turns it takes, with the screen's texts around the count. The
// callers pass the line's size, 0x100, which it does not read.
void city_form_print_production(rc::Cpu& c, CityForm self, CityProductionText out, uint32_t size);

// The screen opened on a city (0x004216a0, C3X's
// City_Form_open), unless it shows one already: the main screen's state
// kept (the message log's and two other windows' being shown, the zoom),
// the zoom out of the map and the advisors closed, the map centred two
// tiles above the city, the draft button enabled where the city can draft
// and it is the screen player's (or any outside a network game with the
// debug bits' 4), the citizens drawn, the tutorial stepped, and the
// controls' buttons set up for the player's city, or showing only for
// another's; then the popups closed and the screen's modal loop run, which
// returns as it closes.
void city_form_show(rc::Cpu& c, CityForm self, uint32_t city, int32_t opener);

// The screen's keys (0x0041f6d0): with Shift and Ctrl stripped
// from `key` (the character only lowered or raised, as the window's keys
// do), nothing for another's city but Esc and Enter (unless outside a
// network game with the debug bits' 4); Delete takes the selected order
// off the queue (all but the first with Shift, sent in a network game),
// Esc and Enter close the screen with their sounds, F1 to F6 close it to
// that advisor, the arrows go to the previous and next city, G opens the
// governor (with Ctrl toggles the map's grid), Q with Shift keeps the
// queue as the player's, without sets the kept one where the city can
// build it, H hurries, and with the debug bits' 4 outside a network game
// S adds 100 shields up to the order's cost, A a citizen, B an improvement
// of the player's choice. It returns 1.
uint32_t city_form_key_down(rc::Cpu& c, CityForm self, uint32_t character, uint32_t key);

// The mouse moved over the screen (0x0041e2c0, a slot of its
// vtable): only for the player's city (or another's outside a network game
// with the debug bits' 4), the region it is over found (the screen's map
// of regions, where some need the city to make something of a yield, then
// boxes of its panels), the cursor set as the preferences' 0x80000 has it,
// and a sound played as it enters another; over the citizens, the one
// under it highlighted with the tile it works and its tip; over the rows
// of the units in the city, the unit's name as a tip. It does nothing
// to the game.
void city_form_mouse_move(rc::Cpu& c, CityForm self, int32_t x, int32_t y);

// The screen's art read, its buttons made and its texts read (0x00417520):
// each picture of `City Screen` that the scenario resolves to
// another path than the copy of its name the screen kept, read and cut into
// the screen's sprites (a cell at a time for the icons and buttons, whole
// for the backgrounds and bars, in arrays of the heap for the luxuries'
// icons); the controls' buttons made at their places beside the screen's
// middle with their pictures and tooltips from the labels; and, where
// Text\labels.txt resolves anew, its sections' lines kept in blocks of the
// heap and the regions of the mouse's sounds and tips set. The two old
// arrays of sprites, the first two of sprite_arrays, are deleted.
void city_form_load_art(rc::Cpu& c, CityForm self);

// The screen drawn (0x004196f0, C3X's City_Form_draw, its vtable's draw at
// .rdata 0x00665908): its background
// and map with the city's tiles' yields and border, the citizens, the
// header, the improvements' list; the culture with its bar, the turns to
// the borders' expansion and its count against the next power of the
// border factor; the food with the turns to grow (or to starve), the
// shields, the commerce with its corruption and its tax, science and
// luxury at their rates, each with its icons; the food's and the shields'
// stocks; the luxuries, the strategic resources (or the button that shows
// them, past 8); the units in the city with their scroll bar, the
// pollution, the production's picture and turns, and the buttons.
void city_form_draw(rc::Cpu& c, CityForm self);

// The form made (0x00416170): its members constructed, its vtables put in,
// its lists of their classes, nothing shown, read or held.
CityForm city_form_construct(rc::Cpu& c, CityForm self);

// The form ended (0x004168c0): its texts and arrays of sprites freed, its
// members destroyed, last constructed first.
void city_form_destruct(rc::Cpu& c, CityForm self);

// Its deleting destructor (0x004167e0): ended, and freed where `flags`
// has 1.
CityForm city_form_delete(rc::Cpu& c, CityForm self, uint32_t flags);

// A button of the screen pressed (0x0041b6c0, its vtable's slot 0xd4), by
// its id (CityForm::ButtonId), only the close and the City View for
// another's city (but outside a network game with the debug bits' 4): the
// production list and its queue shown or closed, the City View opened, the
// screen closed, the next or the previous city, the production hurried, a
// citizen drafted (sent as a message in a network game), the governor
// opened, or a popup of the city's strategic resources and the player's
// count of each.
void city_form_button(rc::Cpu& c, CityForm self, int32_t id);

// The production list's callbacks (cdecl): a row's picture (0x0041c680,
// ListBox::row_draw), the unit's icon in its owner's colours or the
// improvement's, at (x, y) on `form`; and a row's text (0x004237c0,
// ListBox::unknown_50), the order's name and its turns apart at their `|`,
// in the row's two halves: 1, or 0 for a text without one.
void city_form_draw_production_row(rc::Cpu& c, uint32_t form, int32_t id, int32_t row, int32_t x, int32_t y);
uint32_t city_form_draw_production_text(rc::Cpu& c, uint32_t form, int32_t id, int32_t row, UiRect box,
                                        gaddr<const char> text);

// The production list made and shown in the queue's window (0x0041cd80;
// the callers' 1 is not read): the units the city can build, by era and
// land, sea and air, then its improvements (plain, of capitalization's
// kind, wonders, small wonders and the spaceship's parts), each a row of
// its order's text, of a value of 1 where it is queued, built or not yet
// buildable.
void city_form_production_open(rc::Cpu& c, CityForm self, uint32_t unused);

// The production queue's list filled and shown (0x0041da40): a row of each
// order queued, numbered from 2, and an empty one where there is room; the
// city's chosen row chosen.
void city_form_queue_fill(rc::Cpu& c, CityForm self);

// The production queue's window shown (0x0041de90): its box and title, its
// list where not yet shown, the production list, and its bar.
void city_form_queue_open(rc::Cpu& c, CityForm self);

// Each row of the production list given its order's text anew (0x004251e0),
// the other one with `alternate`.
void city_list_relabel(rc::Cpu& c, TaggedListBox self, uint32_t alternate);

// A key down or up (0x0041f310, the vtable's slot 0x148): for the player's
// city (or another's outside a network game with the debug bits' 4),
// Shift's held over the production queue shows the list's other texts and
// the queue's other title until it is let go; the tutorial told of the key;
// then the window's handling of it, whose result it returns.
uint32_t city_form_key_up_down(rc::Cpu& c, CityForm self, uint32_t key, uint32_t down);

// The mouse's wheel (0x004257c0, the vtable's slot 0x64): over the units in
// the city, their rows scrolled by one. The scroll bar's change of them
// (0x00425830).
void city_form_wheel(rc::Cpu& c, CityForm self, int32_t delta, int32_t x, int32_t y);
void city_form_units_scroll(rc::Cpu& c, CityForm self, int32_t id, int32_t position);

// The network's messages of the screen (its connection's, mp_object): a
// tile of the city's worked or not (0x00471940, with the tile's index
// among its 21), an improvement sold (0x004747f0) and the queue emptied
// (0x00474e60), each sent where the connection is up.
void mp_send_work_tile(rc::Cpu& c, MpObject self, uint32_t city, int32_t index);
void mp_send_sell_improvement(rc::Cpu& c, MpObject self, int32_t city, int32_t building, uint32_t flag);
void mp_send_clear_queue(rc::Cpu& c, MpObject self, int32_t city);

// A press on a tile of the city's on the map (0x00420480): for the player's
// city, or another's with the debug bits' 8, the tile among its 21 worked
// or not (as a network message in a network game). Whether it was one.
bool city_form_click_tile(rc::Cpu& c, CityForm self, int32_t x, int32_t y);

// The left button released (0x0041fdf0, the vtable's slot 0x74): for the
// player's city (or another's outside a network game with the debug bits'
// 4), the production list and queue closed, then a tile of the city's or a
// citizen clicked.
void city_form_left_up(rc::Cpu& c, CityForm self, int32_t x, int32_t y);

// The right button pressed (0x0041ffb0, the vtable's slot 0x80): the
// Civilopedia's topic of the part of the screen under the mouse (the
// corruption, the citizens' moods, the culture, the resources, the
// commerce, shields and food, the pollution, the hurry), or the menu of a
// unit of the city's list.
void city_form_right_click(rc::Cpu& c, CityForm self, int32_t x, int32_t y);

// The menu of the commands on the `row`th unit in the city (0x00422440):
// woken, fortified, disbanded or upgraded (in a network game as messages,
// a disbanding or an upgrade once the player confirms it).
void city_form_unit_menu(rc::Cpu& c, CityForm self, int32_t x, int32_t y, int32_t row);

// An improvement's menu (0x00422b90): its sale where it can be sold, which
// asks first, and its Civilopedia's entries, the improvement's and those
// of its happy faces, its maintenance and its culture.
void city_form_improvement_popup(rc::Cpu& c, CityForm self, int32_t building);

} // namespace ui
} // namespace civ3

CIV3_NATIVE(thiscall, civ3::ui::mp_send_work_tile, mp_send_work_tile);
CIV3_NATIVE(thiscall, civ3::ui::mp_send_sell_improvement, mp_send_sell_improvement);
CIV3_NATIVE(thiscall, civ3::ui::mp_send_clear_queue, mp_send_clear_queue);
CIV3_NATIVE(thiscall, civ3::ui::city_form_click_tile, city_form_click_tile);
CIV3_NATIVE(thiscall, civ3::ui::city_form_left_up, city_form_left_up);
CIV3_NATIVE(thiscall, civ3::ui::city_form_right_click, city_form_right_click);
CIV3_NATIVE(thiscall, civ3::ui::city_form_unit_menu, city_form_unit_menu);
CIV3_NATIVE(thiscall, civ3::ui::city_form_improvement_popup, city_form_improvement_popup);
CIV3_NATIVE(thiscall, civ3::ui::city_form_button, city_form_button);
CIV3_NATIVE(cdecl, civ3::ui::city_form_draw_production_row, city_form_draw_production_row);
CIV3_NATIVE(cdecl, civ3::ui::city_form_draw_production_text, city_form_draw_production_text);
CIV3_NATIVE(thiscall, civ3::ui::city_form_production_open, city_form_production_open);
CIV3_NATIVE(thiscall, civ3::ui::city_form_queue_fill, city_form_queue_fill);
CIV3_NATIVE(thiscall, civ3::ui::city_form_queue_open, city_form_queue_open);
CIV3_NATIVE(thiscall, civ3::ui::city_list_relabel, city_list_relabel);
CIV3_NATIVE(thiscall, civ3::ui::city_form_key_up_down, city_form_key_up_down);
CIV3_NATIVE(thiscall, civ3::ui::city_form_wheel, city_form_wheel);
CIV3_NATIVE(thiscall, civ3::ui::city_form_units_scroll, city_form_units_scroll);
CIV3_NATIVE(thiscall, civ3::ui::city_form_construct, city_form_construct);
CIV3_NATIVE(thiscall, civ3::ui::city_form_destruct, city_form_destruct);
CIV3_NATIVE(thiscall, civ3::ui::city_form_delete, city_form_delete);
CIV3_NATIVE(thiscall, civ3::ui::city_form_refresh, city_form_refresh);
CIV3_NATIVE(thiscall, civ3::ui::city_form_draw_yields, city_form_draw_yields);
CIV3_NATIVE(thiscall, civ3::ui::city_form_draw_border, city_form_draw_border);
CIV3_NATIVE(thiscall, civ3::ui::city_form_draw_food, city_form_draw_food);
CIV3_NATIVE(cdecl, civ3::ui::city_form_draw_improvement_icons, city_form_draw_improvement_icons);
CIV3_NATIVE(thiscall, civ3::ui::city_form_print_production, city_form_print_production);
CIV3_NATIVE(thiscall, civ3::ui::city_form_show, city_form_show);
CIV3_NATIVE(thiscall, civ3::ui::city_form_key_down, city_form_key_down);
CIV3_NATIVE(thiscall, civ3::ui::city_form_mouse_move, city_form_mouse_move);
CIV3_NATIVE(thiscall, civ3::ui::city_form_load_art, city_form_load_art);
CIV3_NATIVE(thiscall, civ3::ui::city_form_draw, city_form_draw);
CIV3_NATIVE(thiscall, civ3::ui::city_form_center, city_form_center);
CIV3_NATIVE(thiscall, civ3::ui::city_form_close_queue, city_form_close_queue);
CIV3_NATIVE(thiscall, civ3::ui::city_form_close_production, city_form_close_production);
CIV3_NATIVE(thiscall, civ3::ui::city_form_close, city_form_close);
CIV3_NATIVE(thiscall, civ3::ui::city_form_next_city, city_form_next_city);
CIV3_NATIVE(thiscall, civ3::ui::city_form_previous_city, city_form_previous_city);
CIV3_NATIVE(thiscall, civ3::ui::city_form_queue_set, city_form_queue_set);
CIV3_NATIVE(thiscall, civ3::ui::city_form_queue_changed, city_form_queue_changed);
CIV3_NATIVE(thiscall, civ3::ui::city_form_lay_out_production, city_form_lay_out_production);
CIV3_NATIVE(thiscall, civ3::ui::city_form_choose_order, city_form_choose_order);
CIV3_NATIVE(thiscall, civ3::ui::city_form_after_draft, city_form_after_draft);
CIV3_NATIVE(thiscall, civ3::ui::city_form_citizen_place, city_form_citizen_place);
CIV3_NATIVE(thiscall, civ3::ui::city_form_citizen_tip, city_form_citizen_tip);
CIV3_NATIVE(thiscall, civ3::ui::city_form_draw_highlighted_yields, city_form_draw_highlighted_yields);
CIV3_NATIVE(thiscall, civ3::ui::city_form_hover_tile, city_form_hover_tile);
CIV3_NATIVE(thiscall, civ3::ui::city_form_unit_row_at, city_form_unit_row_at);
CIV3_NATIVE(thiscall, civ3::ui::city_form_list_refresh, city_form_list_refresh);
CIV3_NATIVE(thiscall, civ3::ui::tagged_list_box_set_rect, tagged_list_box_set_rect);
CIV3_NATIVE(thiscall, civ3::ui::city_form_building_icon, city_form_building_icon);
CIV3_NATIVE(thiscall, civ3::ui::city_form_load_improvement_art, city_form_load_improvement_art);
CIV3_NATIVE(cdecl, civ3::ui::city_form_draw_improvement_text, city_form_draw_improvement_text);
CIV3_NATIVE(thiscall, civ3::ui::city_form_fill_improvements, city_form_fill_improvements);
CIV3_NATIVE(thiscall, civ3::ui::city_form_draw_stock, city_form_draw_stock);
CIV3_NATIVE(thiscall, civ3::ui::city_form_draw_header, city_form_draw_header);
CIV3_NATIVE(thiscall, civ3::ui::luxury_entry_set, luxury_entry_set);
CIV3_NATIVE(thiscall, civ3::ui::luxury_list_sort, luxury_list_sort);
CIV3_NATIVE(thiscall, civ3::ui::city_form_draw_luxuries, city_form_draw_luxuries);
CIV3_NATIVE(thiscall, civ3::ui::city_form_draw_unit_art, city_form_draw_unit_art);
CIV3_NATIVE(thiscall, civ3::ui::city_form_draw_production_art, city_form_draw_production_art);
CIV3_NATIVE(thiscall, civ3::ui::city_form_order_text, city_form_order_text);
CIV3_NATIVE(thiscall, civ3::ui::city_form_load_unit_art, city_form_load_unit_art);
CIV3_NATIVE(thiscall, civ3::ui::city_form_draw_citizens, city_form_draw_citizens);

CIV3_NATIVE(thiscall, civ3::ui::city_list_draw_row, city_list_draw_row);
CIV3_NATIVE(thiscall, civ3::ui::city_production_button_draw, city_production_button_draw);
CIV3_NATIVE(thiscall, civ3::ui::city_list_right_press, city_list_right_press);

CIV3_NATIVE(thiscall, civ3::ui::city_form_surface_delete, city_form_surface_delete);
CIV3_NATIVE(thiscall, civ3::ui::city_production_button_delete, city_production_button_delete);
CIV3_NATIVE(thiscall, civ3::ui::city_production_button_part_delete, city_production_button_part_delete);
CIV3_NATIVE(thiscall, civ3::ui::scroll_bar_delete, scroll_bar_delete);
CIV3_NATIVE(thiscall, civ3::ui::scroll_bar_part_delete, scroll_bar_part_delete);
CIV3_NATIVE(thiscall, civ3::ui::city_list_delete, city_list_delete);
CIV3_NATIVE(thiscall, civ3::ui::city_list_surface_delete, city_list_surface_delete);
CIV3_NATIVE(thiscall, civ3::ui::city_list_part_delete, city_list_part_delete);
CIV3_NATIVE(thiscall, civ3::ui::tagged_list_box_slot_1c, tagged_list_box_slot_1c);
CIV3_NATIVE(thiscall, civ3::ui::tagged_list_box_slot_64, tagged_list_box_slot_64);
CIV3_NATIVE(thiscall, civ3::ui::tagged_list_box_slot_6c, tagged_list_box_slot_6c);
CIV3_NATIVE(thiscall, civ3::ui::tagged_list_box_slot_70, tagged_list_box_slot_70);
CIV3_NATIVE(thiscall, civ3::ui::tagged_list_box_slot_74, tagged_list_box_slot_74);
CIV3_NATIVE(thiscall, civ3::ui::tagged_list_box_slot_78, tagged_list_box_slot_78);
CIV3_NATIVE(thiscall, civ3::ui::tagged_list_box_slot_98, tagged_list_box_slot_98);
CIV3_NATIVE(thiscall, civ3::ui::tagged_list_box_slot_9c, tagged_list_box_slot_9c);
CIV3_NATIVE(thiscall, civ3::ui::tagged_list_box_slot_e4, tagged_list_box_slot_e4);
CIV3_NATIVE(thiscall, civ3::ui::tagged_list_box_slot_e8, tagged_list_box_slot_e8);
CIV3_NATIVE(thiscall, civ3::ui::tagged_list_box_slot_f0, tagged_list_box_slot_f0);
CIV3_NATIVE(thiscall, civ3::ui::tagged_list_box_part_attach, tagged_list_box_part_attach);
CIV3_NATIVE(thiscall, civ3::ui::tagged_list_box_key_down, tagged_list_box_key_down);
CIV3_NATIVE(thiscall, civ3::ui::improvements_list_slot_74, improvements_list_slot_74);
CIV3_NATIVE(thiscall, civ3::ui::improvements_list_slot_80, improvements_list_slot_80);
CIV3_NATIVE(thiscall, civ3::ui::improvements_list_slot_84, improvements_list_slot_84);

CIV3_NATIVE(thiscall, civ3::ui::city_production_button_right_click, city_production_button_right_click);
CIV3_NATIVE(cdecl, civ3::ui::city_form_production_choose, city_form_production_choose);
CIV3_NATIVE(thiscall, civ3::ui::luxury_list_construct, luxury_list_construct);
CIV3_NATIVE(thiscall, civ3::ui::luxury_list_reset, luxury_list_reset);
