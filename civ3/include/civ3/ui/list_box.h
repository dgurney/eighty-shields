// The list box: a control of rows of text, each with an id, that the player
// picks one of, scrolled when they do not all fit; the scenario list's box
// and the file browser's are ones. An MSVC class with two virtual bases
// (C3X's Base_List_Box): the form it is drawn in and its list's part, whose
// rows are a name list. The compiler inlines its getters.
#pragma once

#include "civ3/engine/arena.h"

#include "civ3/engine/drawing.h"
#include "civ3/guest/code.h"
#include "civ3/guest/native.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/name_list.h"
#include "civ3/guest/view.h"

namespace civ3 {
struct Civilopedia;
}

namespace civ3 {

// The list's part (ListBox::base), 0xfc bytes, the second virtual base: its
// place, size and look, which the box's owner sets before it attaches the
// box (list_part_set_bounds, list_part_set_fonts and list_set_normal_text_style take
// it), and its rows. Its reset (list_part_reset) empties the rows and
// sets the rest from its defaults.
struct ListBoxBaseLayout {
	vptr vtable;                       // 0x00, slot 4 attaches the box (list_box_attach)
	embed<Arena> arena;                // 0x04, the rows' own, of allocation_bytes
	gaddr<Arena> external_arena;       // 0x1c, an arena of the owner's for the rows (list_part_set_arena)
	int32_t allocation_bytes;          // 0x20, the rows' arena's size; 0 for the heap, -1 for none set
	// Its look (Look): which of its size it keeps and whether it tells its
	// parent of a choice; 3 once its bounds are set.
	uint32_t flags;                    // 0x24
	int32_t x;                         // 0x28, in its parent
	int32_t y;                         // 0x2c
	int32_t width;                     // 0x30
	int32_t height;                    // 0x34
	int32_t text_indent;               // 0x38, which a row's text leaves at its left (the radio list's and the check box's pictures)
	int32_t top_margin;                // 0x3c, above the rows, where the mouse finds none
	int32_t unknown_40;                // 0x40, below the rows, as the top margin is above them (the measure)
	int32_t margin;                    // 0x44, at the left and the right of the columns
	int32_t gap;                       // 0x48, between rows and between columns
	// A row's height, or -1 for the pictures' (the radio list's and the
	// check box's measures).
	int32_t unknown_4c;                // 0x4c, 0x1e from the scenario screen
	// The radio list's and the check box's measures' columns, and the most
	// rows a column takes.
	int32_t column_count;              // 0x50
	int32_t most_column_rows;          // 0x54
	// Rows in columns: their count (1 for a box of one column, which
	// scrolls up and down; more scroll across), and the rows of each.
	int32_t columns;                   // 0x58
	int32_t column_rows;               // 0x5c
	// The size the box is made with: `width` and `height`, unless its draw
	// asks for its own.
	int32_t window_width;              // 0x60
	int32_t window_height;             // 0x64
	// A column's width and a row's height, which the measures set.
	int32_t column_width;              // 0x68
	int32_t row_height;                // 0x6c
	uint32_t background;               // 0x70, the colour the list box fills its window with (form_clear)
	// The text's three fonts and styles, as the box's surface takes them
	// (SurfaceLayout's).
	gaddr<DrawingFont> fonts[3];       // 0x74
	int32_t text_colors[3];            // 0x80
	int32_t shadow_colors[3];          // 0x8c
	int32_t shadow_dx[3];              // 0x98
	int32_t shadow_dy[3];              // 0xa4
	// The list box's frame: its colours, and its thickness in pixels.
	uint32_t frame_colors[2];          // 0xb0
	int32_t unknown_b8;                // 0xb8, 1 from the clear
	int32_t focus_color;               // 0xbc, of the dotted frame around the chosen row, or -1 for none
	// The rows: each a name list's item of its text, whose node's id is
	// the row's, and whose tag is its height in lines.
	embed<NameList> rows;              // 0xc0
	int32_t selected;                  // 0xf0, the selected row, or -1
	int32_t hovered_row;               // 0xf4, written by mouse move (0x00618e3b), -1 for none
	int32_t unknown_f8;                // 0xf8, the radio list's row the mouse was last over
};
static_assert(offsetof(ListBoxBaseLayout, x) == 0x28);
static_assert(offsetof(ListBoxBaseLayout, height) == 0x34);
static_assert(offsetof(ListBoxBaseLayout, text_indent) == 0x38);
static_assert(offsetof(ListBoxBaseLayout, flags) == 0x24);
static_assert(offsetof(ListBoxBaseLayout, top_margin) == 0x3c);
static_assert(offsetof(ListBoxBaseLayout, margin) == 0x44);
static_assert(offsetof(ListBoxBaseLayout, background) == 0x70);
static_assert(offsetof(ListBoxBaseLayout, frame_colors) == 0xb0);
static_assert(offsetof(ListBoxBaseLayout, gap) == 0x48);
static_assert(offsetof(ListBoxBaseLayout, unknown_4c) == 0x4c);
static_assert(offsetof(ListBoxBaseLayout, column_count) == 0x50);
static_assert(offsetof(ListBoxBaseLayout, most_column_rows) == 0x54);
static_assert(offsetof(ListBoxBaseLayout, column_width) == 0x68);
static_assert(offsetof(ListBoxBaseLayout, row_height) == 0x6c);
static_assert(offsetof(ListBoxBaseLayout, focus_color) == 0xbc);
static_assert(offsetof(ListBoxBaseLayout, unknown_f8) == 0xf8);
static_assert(offsetof(ListBoxBaseLayout, columns) == 0x58);
static_assert(offsetof(ListBoxBaseLayout, column_rows) == 0x5c);
static_assert(offsetof(ListBoxBaseLayout, window_width) == 0x60);
static_assert(offsetof(ListBoxBaseLayout, window_height) == 0x64);
static_assert(offsetof(ListBoxBaseLayout, fonts) == 0x74);
static_assert(offsetof(ListBoxBaseLayout, text_colors) == 0x80);
static_assert(offsetof(ListBoxBaseLayout, shadow_colors) == 0x8c);
static_assert(offsetof(ListBoxBaseLayout, shadow_dx) == 0x98);
static_assert(offsetof(ListBoxBaseLayout, shadow_dy) == 0xa4);
static_assert(offsetof(ListBoxBaseLayout, unknown_b8) == 0xb8);
static_assert(offsetof(ListBoxBaseLayout, rows) == 0xc0);
static_assert(offsetof(ListBoxBaseLayout, selected) == 0xf0);
static_assert(offsetof(ListBoxBaseLayout, hovered_row) == 0xf4);
static_assert(sizeof(ListBoxBaseLayout) == 0xfc);

struct ListBoxBase : View<ListBoxBase, ListBoxBaseLayout> {
	using View::View;
	VptrField vfptr() const { return vtable(); }
	CIV3_FIELDS(vtable, arena, external_arena, allocation_bytes, flags, x, y, width, height, text_indent, top_margin,
	            unknown_40, margin, gap, unknown_4c, column_count, most_column_rows, columns, column_rows,
	            window_width, window_height, column_width, row_height, background, fonts, text_colors, shadow_colors,
	            shadow_dx, shadow_dy, frame_colors, unknown_b8, focus_color, rows, selected, hovered_row,
	            unknown_f8)
	CIV3_VIRTUAL(attach_to_window, attach, uint32_t(uint32_t, int32_t, int32_t, uint32_t))

	enum Look : uint32_t {
		fixed_height = 0x1,            // its `height` kept, the rows that fit it shown
		fixed_width = 0x2,             // its `width` kept, the rows' texts wrapped to it
		tells_parent = 0x4,            // its parent's slot 0xd4 called as a row is chosen
	};

	static constexpr uint32_t attach = 0x4;
	CIV3_VIRTUAL(attach_to, attach, int32_t(Window, int32_t, int32_t, uint32_t))

	// The rows a step of the scroll bar moves by: a column's.
	int32_t step() const { return columns() > 1 ? column_rows() : 1; }
};

// A list box's callbacks of its rows, as it calls them.
using ListRowDraw = Code<void(Form, int32_t, int32_t, int32_t, int32_t, int32_t)>;
using ListRowText = Code<uint32_t(Form, int32_t, int32_t, UiRect, gaddr<const char>)>;
using ListRowBackground = Code<uint32_t(Form, int32_t, int32_t, UiRect)>;

// The list box (constructor 0x00615ce0), 0x6d8 bytes with its
// virtual bases: the form at 0x64 and the list's part at 0x5dc, which its
// vbtable's second and third entries place from the vbptr. Its own fields
// are its look and the rows it shows.
struct ListBoxLayout {
	vptr vtable;                       // 0x00
	vptr vbtable;                      // 0x04
	uint8_t look;                      // 0x08, bit 0: the row under the mouse is selected
	uint8_t pad0[0x0c - 0x09];
	int32_t unknown_0c;                // 0x0c, 0 from the clear; rows are marked (several chosen) where set
	int32_t selecting;                 // 0x10, which makes a row's selection redo its work for the selected row
	int32_t layout;                    // 0x14, changed by the draw where the rows no longer fit as they did [guess]
	int32_t unknown_18;                // 0x18, the chosen row's text colour, or -1 for the part's background; -1 from the scenario screen
	uint32_t row_color;                // 0x1c, the chosen row's fill (or tint) where the window has the focus, or -1 for none
	int32_t unknown_20;                // 0x20, the fill's tint in percent (jgl's TintFill), or 0 for a plain fill; 0x24 from the scenario screen
	int32_t mouse_x;                   // 0x24, -1 from the clear
	int32_t mouse_y;                   // 0x28
	int32_t top;                       // 0x2c, the first row shown
	int32_t shown;                     // 0x30, how many rows fit
	int32_t lines;                     // 0x34, the rows' lines added up
	// The chosen row's frame: its two colours and its thickness, which
	// the measure also leaves around each row's text.
	int32_t unknown_38;                // 0x38
	int32_t unknown_3c;                // 0x3c
	int32_t unknown_40;                // 0x40, 0 from the scenario screen
	gaddr<const char> unknown_44;      // 0x44, the sound of the mouse onto a row (a text)
	gaddr<struct SurfaceFrame> frame;  // 0x48, nine sprites, the frame's pieces
	// The callbacks, cdecl, as the box calls them; one that reads fewer of
	// the arguments is stored cast to them (Code::as), as the original's C
	// casts store it.
	ListRowDraw row_draw;              // 0x4c, (form, id, row shown, left, top, height), which draws on a row
	ListRowText draw_entire_row;       // 0x50, (form, id, row, rect, text), handles the row when it returns nonzero
	ListRowBackground draw_row_background; // 0x54, cdecl (form, id, row shown, rect), handles the background when it returns nonzero
	Code<void(int32_t)> on_select;     // 0x58, called with the selected row's id, or null
	Code<void(int32_t)> on_chosen;     // 0x5c, chosen row's id (0x006187e0), or null
	// Fixed bases of a complete ListBox, used during teardown. Derived
	// controls place their bases separately.
	int32_t form_displacement;
	embed<Form> standalone_form;
	int32_t part_displacement;
	embed<ListBoxBase> standalone_part;
};
static_assert(offsetof(ListBoxLayout, vbtable) == 0x04);
static_assert(offsetof(ListBoxLayout, look) == 0x08);
static_assert(offsetof(ListBoxLayout, unknown_0c) == 0x0c);
static_assert(offsetof(ListBoxLayout, selecting) == 0x10);
static_assert(offsetof(ListBoxLayout, layout) == 0x14);
static_assert(offsetof(ListBoxLayout, unknown_18) == 0x18);
static_assert(offsetof(ListBoxLayout, row_color) == 0x1c);
static_assert(offsetof(ListBoxLayout, unknown_20) == 0x20);
static_assert(offsetof(ListBoxLayout, mouse_x) == 0x24);
static_assert(offsetof(ListBoxLayout, top) == 0x2c);
static_assert(offsetof(ListBoxLayout, shown) == 0x30);
static_assert(offsetof(ListBoxLayout, lines) == 0x34);
static_assert(offsetof(ListBoxLayout, unknown_44) == 0x44);
static_assert(offsetof(ListBoxLayout, frame) == 0x48);
static_assert(offsetof(ListBoxLayout, row_draw) == 0x4c);
static_assert(offsetof(ListBoxLayout, draw_entire_row) == 0x50);
static_assert(offsetof(ListBoxLayout, draw_row_background) == 0x54);
static_assert(offsetof(ListBoxLayout, on_select) == 0x58);
static_assert(offsetof(ListBoxLayout, on_chosen) == 0x5c);
static_assert(offsetof(ListBoxLayout, standalone_form) == 0x64);
static_assert(offsetof(ListBoxLayout, standalone_part) == 0x5dc);
static_assert(sizeof(ListBoxLayout) == 0x6d8);

struct ListBox : View<ListBox, ListBoxLayout> {
	using View::View;
	// Slot zero reaches list_box_draw_row (0x00617540) on ListBox and DropList.
	CIV3_VIRTUAL(draw_row, 0x00, void(int32_t))
	CIV3_FIELDS(vtable, vbtable, look, unknown_0c, selecting, layout, unknown_18, row_color, unknown_20, mouse_x, mouse_y,
	            top, shown, lines, unknown_38, unknown_3c, unknown_40, unknown_44, frame, row_draw, draw_entire_row,
	            draw_row_background, on_select, on_chosen, standalone_form, standalone_part)


	// Where the form and the list's part are in a list box's own class: the
	// `this` of the form's slots' bodies (civ3/ui/list_box_form.cpp), which a
	// derived class's thunks give them at the same place from the box, and
	// the attach's.
	static constexpr uint32_t form_at = 0x64, base_at = 0x5dc;
	static ListBox from_form(Form form) { return civ3::containing<ListBox>(form, form_at); }
	static ListBox from_part(ListBoxBase part) { return civ3::containing<ListBox>(part, base_at); }

	// The window's flags (Window::flags) that the attach sets: the scroll
	// bars, and the bits it adds.
	enum Flag : uint32_t {
		scrolls_across = 0x4,
		scrolls_down = 0x8,
		always = 0x20,
		flag_40 = 0x40,                // which adds flag_800
		flag_800 = 0x800,
		parent_flag = 0x1000,          // the parent's, without which the box takes flag_100000
		flag_100000 = 0x100000,
	};

	// The virtual bases, which the vbtable's entries place from the vbptr.
	Form window() const { return vbtable().virtual_base<Form>(1); }
	ListBoxBase base() const { return vbtable().virtual_base<ListBoxBase>(2); }
};

CIV3_GLOBAL(list_box_drawing, list_box_drawing, gaddr<ListBox>);
CIV3_GLOBAL(list_box_shown_row, list_box_shown_row, int32_t);

struct ListBoxLookLayout {
	int32_t frame_light, frame_width, selected_text;
	uint32_t selected_fill;
};
static_assert(offsetof(ListBoxLookLayout, frame_width) == 4);
static_assert(offsetof(ListBoxLookLayout, selected_text) == 8);
static_assert(offsetof(ListBoxLookLayout, selected_fill) == 0xc);
static_assert(sizeof(ListBoxLookLayout) == 0x10);
struct ListBoxLook : View<ListBoxLook, ListBoxLookLayout> {
	using View::View;
	CIV3_FIELDS(frame_light, frame_width, selected_text, selected_fill)
};

struct ListBoxSettingsLayout {
	int32_t frame_dark, selected_tint_percent;
	gaddr<const char> hover_sound;
};
static_assert(offsetof(ListBoxSettingsLayout, selected_tint_percent) == 4);
static_assert(offsetof(ListBoxSettingsLayout, hover_sound) == 8);
static_assert(sizeof(ListBoxSettingsLayout) == 0xc);
struct ListBoxSettings : View<ListBoxSettings, ListBoxSettingsLayout> {
	using View::View;
	CIV3_FIELDS(frame_dark, selected_tint_percent, hover_sound)
};

CIV3_GLOBAL_INIT(the_list_box_look, list_box_look, ListBoxLook, {247, 2, -1, 0xffffffffu});
CIV3_GLOBAL(the_list_box_settings, list_box_settings, ListBoxSettings);

// A list box that keeps a value of each row (constructor
// tagged_list_box_construct), 0x6e8 bytes: the list box's own fields
// (ListBox, whose vbtable places its form at 0x74 and its list's part at
// 0x5ec here), then its own.
struct TaggedListBoxLayout {
	uint8_t list_box[0x60];            // 0x000
	gaddr<uint32_t> values;            // 0x060, each row's value, of the heap, `capacity` of them
	int32_t count;                     // 0x064, the rows added
	int32_t capacity;                  // 0x068
	gaddr<struct CityForm> parent;     // 0x06c, the form it is shown in
	int32_t form_displacement;         // 0x070
	embed<Form> fixed_form;            // 0x074
	int32_t part_displacement;         // 0x5e8
	embed<ListBoxBase> fixed_part;     // 0x5ec
};
static_assert(offsetof(TaggedListBoxLayout, values) == 0x60);
static_assert(offsetof(TaggedListBoxLayout, parent) == 0x6c);
static_assert(offsetof(TaggedListBoxLayout, fixed_form) == 0x74);
static_assert(offsetof(TaggedListBoxLayout, fixed_part) == 0x5ec);
static_assert(sizeof(TaggedListBoxLayout) == 0x6e8);

struct TaggedListBox : View<TaggedListBox, TaggedListBoxLayout> {
	using View::View;
	CIV3_FIELDS(values, count, capacity, parent, fixed_form, fixed_part)

	ListBox box() const { return as<ListBox>(); }

	// Where its form is, as its constructor's vbtable places it (the list
	// box's own fields and the tagged list box's, then the form's vtordisp
	// at 0x70): what its form's slots are given as `this`.
	static constexpr uint32_t form_at = offsetof(TaggedListBoxLayout, fixed_form);
	// And its list part, after the form and its vtordisp at 0x5e8: what
	// the part's slots are given.
	static constexpr uint32_t part_at = offsetof(TaggedListBoxLayout, fixed_part);

	// From the fixed base address after any construction displacement was applied.
	static TaggedListBox from_form(Form form) { return civ3::containing<TaggedListBox>(form, form_at); }
	static TaggedListBox from_part(ListBoxBase part) { return civ3::containing<TaggedListBox>(part, part_at); }
};

CIV3_GLOBAL(list_box_notice, list_box_notice, uint32_t);

namespace ui {

uint32_t list_box_paint(rc::Cpu& c, Form self);
uint32_t list_box_mouse_move(rc::Cpu& c, Form self, int32_t x, int32_t y);
uint32_t list_box_mouse_down(rc::Cpu& c, Form self, int32_t x, int32_t y);
uint32_t list_box_key_down(rc::Cpu& c, Form self, uint32_t key);


// Its constructor (0x00423500): its virtual bases (its form and its list
// part, with its vbtable) where it is the most derived class, the list
// box's own fields, its vtables, and no rows' values or parent.
TaggedListBox tagged_list_box_form_delete(rc::Cpu& c, Form self, uint32_t flags);
TaggedListBox tagged_list_box_surface_delete(rc::Cpu& c, Surface self, uint32_t flags);
TaggedListBox tagged_list_box_part_delete(rc::Cpu& c, ListBoxBase self, uint32_t flags);
uint32_t tagged_list_box_slot_84(rc::Cpu& c, Form self, uint32_t x, uint32_t y);

TaggedListBox tagged_list_box_construct(rc::Cpu& c, TaggedListBox self, uint32_t most_derived);

// Its destructor (0x004235e0), entered at its form: its vtables put back,
// its rows' values freed, then the list box's destructor.
void tagged_list_box_destruct(rc::Cpu& c, Form form);

// Its rows' values freed (0x00427570).
void tagged_list_box_clear_values(rc::Cpu& c, TaggedListBox self);

// Set up for `capacity` rows in `parent` (0x00423660): its values' array
// made where it has none, the box emptied and placed at `rect`.
void tagged_list_box_set_up(rc::Cpu& c, TaggedListBox self, gaddr<void> rect, int32_t capacity, gaddr<void> parent);

// A row of `text` and `id` added, of one line (0x00423750), where there is
// room: `value` kept for it, and `tag` given to its item.
void tagged_list_box_add(rc::Cpu& c, TaggedListBox self, gaddr<const char> text, int32_t id, uint32_t value, uint32_t tag);

// A row of `text` and `id` added (0x00618a10): its height the
// lines its text wraps to in the box's width, but 1 for a `single` one (a
// byte's worth) and where nothing is left of the width, added to the
// box's lines either way. The rows' add's result, or 3 without a text.
int32_t list_box_add(rc::Cpu& c, ListBox self, gaddr<const char> text, int32_t id, uint32_t single);

// The row whose text is `text` but for its case (0x006188c0),
// or -1 (also for no text or no rows); the rows' cursor back where it was.
int32_t list_box_find(rc::Cpu& c, ListBox self, gaddr<const char> text);

// The box emptied (0x00615e80): the cursor's refresh, the
// list's part reset and the box's fields from their defaults.
void list_box_clear(rc::Cpu& c, ListBox self);
void list_box_draw_row(rc::Cpu& c, ListBox box, int32_t row);
uint32_t list_box_draw(rc::Cpu& c, ListBox self);

// The row of `id` selected (0x00615f20), or none where no row
// has it, the parent told.
void list_box_select(rc::Cpu& c, ListBox self, int32_t id);

// Row `row` selected, or none for a negative one (0x00615fa0):
// unless it is selected already (and the box is not
// `selecting`), the box scrolled to show it, its callback called with its
// id, the parent told where `notify` asks (its slots 0x104 with the id and
// 0x100 with the id and list_box_notice, and slot 0x1c of what it holds at
// 0x94), and the box redrawn.
void list_box_select_row(rc::Cpu& c, ListBox self, int32_t row, int32_t notify);

// The box drawn anew (0x00618af0): where its rows no longer
// fit as they did, attached again (whose error it returns), its first row
// selected (or none, where none was) and the input let go; otherwise the
// selected row selected again. Then its scroll bars' ranges, its callback
// and its parent told of the selected row. 0.
int32_t list_box_refresh(rc::Cpu& c, ListBox self);

// The box made in `parent` at (`x`, `y`) with `flags` (ListBox::Flag), a
// method of the list's part (its slot 4; 0x00616720): its
// window's flags, the draw (whose result 7 asks for the box's own size, and
// other errors end it), the window made, its scroll bars set up and
// scrolled to show the selected row, and its surface's fonts and styles. 3
// without a parent, else 0 or an error.
int32_t list_box_attach(rc::Cpu& c, ListBoxBase self, Window parent, int32_t x, int32_t y, uint32_t flags);

// The attach at the list's place, inlined in the original: attach is called
// from `depth` bytes below c.esp, below the caller's frame (civ3::call_at).
int32_t list_box_set_up(rc::Cpu& c, ListBox self, Window parent, uint32_t flags, uint32_t depth = 0);

// The selected row, and its id or that of row `row`
// (0x0060c900, 0x0060c9e0), 0 for no rows; the
// rows' cursor on it.
int32_t list_box_selected(rc::Cpu& c, ListBoxBase self);
int32_t list_box_selected_id(rc::Cpu& c, ListBoxBase self);
int32_t list_box_id_at(rc::Cpu& c, ListBoxBase self, int32_t row);

// The list box's methods of its form's part (civ3/ui/list_box_form.cpp),
// `form` where a list box's own class has its form (ListBox::form_at from
// the box), whatever the class: the deleting destructor; the parent's slots
// 0x20 and 0x24 asked where the window's flags have 0x40; the row under the
// mouse forgotten; the parent's release of the left button (its slot
// 0x74); the form's slots 0x78 and 0x98 with list_box_notice set; the
// form's slot 0xe8; the scroll bar's notice (`how` -2 a column, -1 a row);
// a row chosen (the callback and the parent told); and the wheel.
void list_box_destruct(rc::Cpu& c, Form form);
ListBox list_box_delete(rc::Cpu& c, Form form, uint32_t flags);
gaddr<ScrollBar> control_parent_slot_20(rc::Cpu& c, Form form);
uint32_t control_parent_slot_24(rc::Cpu& c, Form form, uint32_t value);
void list_box_forget_hover(rc::Cpu& c, Form form, uint32_t, uint32_t);
void list_box_parent_slot_74(rc::Cpu& c, Form form, uint32_t x, uint32_t y);
uint32_t list_box_notice_78(rc::Cpu& c, Form form, uint32_t x, uint32_t y);
uint32_t list_box_notice_98(rc::Cpu& c, Form form, uint32_t x, uint32_t y);
uint32_t list_box_form_slot_e8(rc::Cpu& c, Form form, uint32_t how, uint32_t value);
void list_box_scroll(rc::Cpu& c, Form form, int32_t how, int32_t value);
void list_box_chosen(rc::Cpu& c, Form form, uint32_t, uint32_t);
void list_box_wheel(rc::Cpu& c, Form form, int32_t delta, uint32_t, uint32_t);

// The name list's cursor on its next node, and that node's name, or none
// for no node.
gaddr<char> name_list_next_name(rc::Cpu& c, NameList self);

// The cursor on the node of `id`: 1, or 0 with it past
// the last where none has it.
int32_t name_list_find_id(rc::Cpu& c, NameList self, int32_t id);

uint32_t list_part_set_fonts(rc::Cpu& c, ListBoxBase self, DrawingFont main, DrawingFont selected, DrawingFont alternate);
void list_set_normal_text_style(rc::Cpu& c, ListBoxBase self, int32_t color, int32_t shadow, int32_t dx, int32_t dy);
void list_set_selected_text_style(rc::Cpu& c, ListBoxBase self, int32_t color, int32_t shadow, int32_t dx, int32_t dy);
void list_set_alternate_text_style(rc::Cpu& c, ListBoxBase self, int32_t color, int32_t shadow, int32_t dx, int32_t dy);
uint32_t control_set_default_fonts(rc::Cpu& c, DrawingFont main, gaddr<DrawingFont> selected, gaddr<DrawingFont> alternate);
void list_set_default_text_style(rc::Cpu& c, int32_t color, int32_t shadow, int32_t dx, int32_t dy, int32_t style);
void list_part_select_id(rc::Cpu& c, ListBoxBase self, int32_t id);
int32_t list_part_find_id(rc::Cpu& c, ListBoxBase self, int32_t id);

} // namespace ui
} // namespace civ3

CIV3_NATIVE(thiscall, civ3::ui::list_box_add, list_box_add);
CIV3_NATIVE(thiscall, civ3::ui::list_box_find, list_box_find);
CIV3_NATIVE(thiscall, civ3::ui::list_box_clear, list_box_clear);
CIV3_NATIVE(thiscall, civ3::ui::list_box_draw_row, list_box_draw_row);
CIV3_NATIVE(thiscall, civ3::ui::list_box_draw, list_box_draw);
CIV3_NATIVE(thiscall, civ3::ui::list_box_select, list_box_select);
CIV3_NATIVE(thiscall, civ3::ui::list_box_select_row, list_box_select_row);
CIV3_NATIVE(thiscall, civ3::ui::list_box_refresh, list_box_refresh);
CIV3_NATIVE(thiscall, civ3::ui::list_box_attach, list_box_attach);
CIV3_NATIVE(thiscall, civ3::ui::list_box_selected_id, list_box_selected_id);
CIV3_NATIVE(thiscall, civ3::ui::list_box_id_at, list_box_id_at);
CIV3_NATIVE(thiscall, civ3::ui::list_box_destruct, list_box_destruct);
CIV3_NATIVE(thiscall, civ3::ui::list_box_delete, list_box_delete);
CIV3_NATIVE(thiscall, civ3::ui::control_parent_slot_20, control_parent_slot_20);
CIV3_NATIVE(thiscall, civ3::ui::control_parent_slot_24, control_parent_slot_24);
CIV3_NATIVE(thiscall, civ3::ui::list_box_forget_hover, list_box_forget_hover);
CIV3_NATIVE(thiscall, civ3::ui::list_box_parent_slot_74, list_box_parent_slot_74);
CIV3_NATIVE(thiscall, civ3::ui::list_box_notice_78, list_box_notice_78);
CIV3_NATIVE(thiscall, civ3::ui::tagged_list_box_construct, tagged_list_box_construct);
CIV3_NATIVE(thiscall, civ3::ui::tagged_list_box_destruct, tagged_list_box_destruct);
CIV3_NATIVE(thiscall, civ3::ui::tagged_list_box_clear_values, tagged_list_box_clear_values);
CIV3_NATIVE(thiscall, civ3::ui::tagged_list_box_set_up, tagged_list_box_set_up);
CIV3_NATIVE(thiscall, civ3::ui::tagged_list_box_add, tagged_list_box_add);
CIV3_NATIVE(thiscall, civ3::ui::list_box_notice_98, list_box_notice_98);
CIV3_NATIVE(thiscall, civ3::ui::list_box_form_slot_e8, list_box_form_slot_e8);
CIV3_NATIVE(thiscall, civ3::ui::list_box_scroll, list_box_scroll);
CIV3_NATIVE(thiscall, civ3::ui::list_box_chosen, list_box_chosen);
CIV3_NATIVE(thiscall, civ3::ui::list_box_wheel, list_box_wheel);

CIV3_NATIVE(thiscall, civ3::ui::list_part_set_fonts, list_part_set_fonts);
CIV3_NATIVE(thiscall, civ3::ui::list_set_normal_text_style, list_set_normal_text_style);
CIV3_NATIVE(thiscall, civ3::ui::list_set_selected_text_style, list_set_selected_text_style);
CIV3_NATIVE(thiscall, civ3::ui::list_set_alternate_text_style, list_set_alternate_text_style);
CIV3_NATIVE(cdecl, civ3::ui::control_set_default_fonts, control_set_default_fonts);
CIV3_NATIVE(cdecl, civ3::ui::list_set_default_text_style, list_set_default_text_style);
CIV3_NATIVE(thiscall, civ3::ui::list_part_select_id, list_part_select_id);
CIV3_NATIVE(thiscall, civ3::ui::list_part_find_id, list_part_find_id);

CIV3_NATIVE(thiscall, civ3::ui::list_box_paint, list_box_paint);
CIV3_NATIVE(thiscall, civ3::ui::list_box_mouse_move, list_box_mouse_move);
CIV3_NATIVE(thiscall, civ3::ui::list_box_mouse_down, list_box_mouse_down);
CIV3_NATIVE(thiscall, civ3::ui::list_box_key_down, list_box_key_down);

CIV3_NATIVE(thiscall, civ3::ui::tagged_list_box_form_delete, tagged_list_box_form_delete);
CIV3_NATIVE(thiscall, civ3::ui::tagged_list_box_surface_delete, tagged_list_box_surface_delete);
CIV3_NATIVE(thiscall, civ3::ui::tagged_list_box_part_delete, tagged_list_box_part_delete);
CIV3_NATIVE(thiscall, civ3::ui::tagged_list_box_slot_84, tagged_list_box_slot_84);

namespace civ3::ui {
civ3::ListBox list_box_construct(rc::Cpu& c, ListBox self, uint32_t most_derived);
} // namespace civ3::ui

CIV3_NATIVE(thiscall, civ3::ui::list_box_construct, list_box_construct);
