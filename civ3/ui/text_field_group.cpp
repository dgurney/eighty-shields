// The text field group: the popup's script's choice of kind 4, up to ten
// labelled edit fields. It derives virtually from the form and the list
// part: its vbptr at 0 (vbtable 0x00671f80), the form at its +0x8c and the
// list's part at +0x604 where it is the most derived class. The list part's
// rows are the fields' names; its cells' measures place the fields, a column
// of rows by a row of columns. Here are its constructor, its reset and
// destructor, its rows' add, its layout, its fields' making and its paint.
#include "civ3/guest/frame.h"
#include "civ3/engine/native/drawing.h"
#include "civ3/engine/native/form.h"
#include "civ3/engine/native/surface_drawing.h"
#include "civ3/engine/native/text_alignment.h"
#include "civ3/engine/native/text_markup.h"
#include "civ3/engine/native/window_create.h"
#include "civ3/ui/native/edit_field.h"
#include "civ3/ui/native/text_field_group.h"
#include "civ3/crt/runtime.h"
#include "civ3/guest/bytes.h"
#include "civ3/ui/text_field_group.h"
#include "civ3/guest/override.h"
#include "civ3/ui/list_part.h"
#include "civ3/ui/name_list.h"
#include "civ3/ui/text_field.h"

#include <climits>


namespace {

using civ3::TextFieldGroup;
using civ3::NameList;
using civ3::ListBoxBase;
using civ3::Form;

constexpr uint32_t default_limit = 10;
CIV3_GLOBAL(default_group_state, text_field_group_default_84, uint32_t);

uint32_t u(int32_t v) { return static_cast<uint32_t>(v); }

void set_vtables(rc::Cpu& c, TextFieldGroup self) {
	const Form form = self.form();
	const ListBoxBase part = self.part();
	form.window().vtable() = CIV3_VTABLE(text_field_group_form_vtable).addr;
	form.surface().vtable() = CIV3_VTABLE(text_field_group_surface_vtable).addr;
	part.vtable() = CIV3_VTABLE(text_field_group_part_vtable).addr;
	civ3::Bytes(c, form.addr - 4).at<uint32_t>(0) = form.addr - self.fixed_form().addr;
	civ3::Bytes(c, part.addr - 4).at<uint32_t>(0) = part.addr - self.fixed_part().addr;
}

// The surface's text styles and fonts from the list part's: its normal,
// braced and bracketed styles (each four words, a word apart) and its three
// fonts.
void style(rc::Cpu& c, uint32_t surface, ListBoxBase part) {
	civ3::direct<civ3::engine::surface_set_style0>(c, civ3::Surface(c, surface), u(part.text_colors()[0]),
		u(part.shadow_colors()[0]), u(part.shadow_dx()[0]), u(part.shadow_dy()[0]));
	civ3::direct<civ3::engine::surface_set_style_braces>(c, civ3::Surface(c, surface), u(part.text_colors()[1]),
		u(part.shadow_colors()[1]), u(part.shadow_dx()[1]), u(part.shadow_dy()[1]));
	civ3::direct<civ3::engine::surface_set_style_brackets>(c, civ3::Surface(c, surface), u(part.text_colors()[2]),
		u(part.shadow_colors()[2]), u(part.shadow_dx()[2]), u(part.shadow_dy()[2]));
	civ3::direct<civ3::engine::surface_set_font>(c, civ3::Surface(c, surface),
		civ3::DrawingFont(c, part.fonts()[0].get()), civ3::DrawingFont(c, part.fonts()[1].get()),
		civ3::DrawingFont(c, part.fonts()[2].get()), civ3::DrawingFont(c, 0));
}

// The rows' list's cursor put on the last row (the list's inlined seek of
// index count - 1, a step back from the first): on the first where it has
// none.
void seek_last(NameList list) {
	const int32_t n = list.count();
	if (n < 0) return;
	list.cursor() = list.first().get();
	if (n < 1) return;
	list.cursor() = list.at_cursor().prev().get();
	list.index() = n - 1;
}

// The next row's name: the cursor moved on (back to the first after the
// last), and its item's name, read as the original does where the list has
// no first row (address 4); 0 without a cursor.
uint32_t next_name(rc::Cpu& c, NameList list) {
	const uint32_t first = list.first();
	list.advance();
	if (!list.cursor()) return 0;
	return first ? list.current().name().get() : civ3::NameItem(c, 0).name().get();
}

int32_t divide(rc::Cpu& c, int32_t a, int32_t b) {
	if (b == 0 || (a == INT_MIN && b == -1)) civ3::divide_error(c, "text_field_layout");
	return a / b;
}

} // namespace

// Its constructor (0x0061f460): where it is the most derived class (its
// argument), its vbptr and its virtual bases; then its vtables, no fields
// or labels, the limits 10 and its +0x84 from 0x00cc37b8.
TextFieldGroup civ3::ui::text_field_group_construct(rc::Cpu& c, TextFieldGroup self, uint32_t most_derived) {
	if (most_derived) {
		self.vbtable() = CIV3_VTABLE(text_field_group_vbtable);
		civ3::direct<civ3::engine::form_construct>(c, self.fixed_form());
		direct<list_part_construct>(c, self.fixed_part());
	}
	set_vtables(c, self);
	for (uint32_t k = 0; k < TextFieldGroup::count; ++k) {
		self.fields()[k] = nullptr;
		self.labels()[k] = nullptr;
		self.limits()[k] = default_limit;
	}
	self.unknown_84() = default_group_state(c);
	return self;
}
CIV3_ADAPTER(text_field_base_construct, civ3::ui::text_field_group_construct);

// Each edit field deleted, its limit restored, and each label freed.
void civ3::ui::text_field_group_reset(rc::Cpu& c, TextFieldGroup self) {
	for (uint32_t k = 0; k < TextFieldGroup::count; ++k) {
		if (const TextField field = *self.fields()[k]; field) {
			field.delete_with(c, 1u);
			self.fields()[k] = nullptr;
			self.limits()[k] = default_limit;
		}
		if (const uint32_t label = self.labels()[k].get()) {
			direct<crt::free>(c, gaddr<void>(label));
			self.labels()[k] = nullptr;
		}
	}
	self.unknown_84() = default_group_state(c);
	direct<list_part_reset>(c, self.part());
}
CIV3_ADAPTER(text_field_reset, civ3::ui::text_field_group_reset);

// The destructor is entered at the form.
void civ3::ui::text_field_group_destruct(rc::Cpu& c, Form form) {
	const TextFieldGroup self = TextFieldGroup::from_form(form);
	set_vtables(c, self);
	direct<text_field_group_reset>(c, self);
}
CIV3_ADAPTER(text_field_form_destruct, civ3::ui::text_field_group_destruct);

// Add the field's name and copy the initial text when supplied.
uint32_t civ3::ui::text_field_group_add(rc::Cpu& c, TextFieldGroup self, gaddr<const char> name,
                                        gaddr<const char> label, uint32_t limit) {
	const NameList list = self.part().rows();
	const uint32_t n = u(list.count());
	if (n == TextFieldGroup::count) return 1;
	if (label.addr) {
		if (const uint32_t old = self.labels()[n].get()) direct<crt::free>(c, gaddr<void>(old));
		const Bytes initial(c, label);
		const uint32_t size = static_cast<uint32_t>(initial.str().size()) + 1;
		const gaddr<void> copy = direct<crt::malloc>(c, size);
		self.labels()[n].set(copy.addr);
		if (!copy.addr) return 4;
		const Bytes destination(c, copy);
		destination.at<uint8_t>(0) = 0;
		destination.copy_forward(c, initial, static_cast<uint32_t>(initial.str().size()) + 1);
	}
	list.name().set(name.addr);
	list.unknown_20() = 0;
	list.tag() = 0;
	if (civ3::direct<civ3::ui::name_list_add>(c, list, static_cast<int32_t>(n))) return 4;
	self.limits()[n] = limit;
	return 0;
}
CIV3_ADAPTER(text_field_init, civ3::ui::text_field_group_add);

// Its layout (0x0061fc60): 7 without rows. Its surface gets the list
// part's styles and fonts; its columns are its rows, at most its +0x54;
// the widest name and label (the label's with the part's gap on each side,
// 10 at least) give its cells' width, a line and the gap their height; its
// size then gives the cells' count across and down, or the cells its size.
uint32_t civ3::ui::text_field_group_layout(rc::Cpu& c, TextFieldGroup self) {
	const ListBoxBase part = self.part();
	const NameList list = part.rows();
	if (!list.count()) return 7;
	const uint32_t surface = self.form().surface().addr;
	style(c, surface, part);
	part.column_rows() = list.count() < part.most_column_rows() ? list.count().get() : part.most_column_rows().get();
	seek_last(list);
	self.widest_name() = 0;
	self.widest_label() = 0;
	const int32_t n = list.count();
	for (int32_t k = 0; k < n; ++k) {
		const uint32_t name = next_name(c, list);
		const int32_t width = static_cast<int32_t>(civ3::direct<civ3::engine::surface_text_width>(c,
			civ3::Surface(c, surface), name));
		if (width > self.widest_name()) self.widest_name() = width;
		const uint32_t label = self.labels()[u(k)].get();
		const int32_t lw = static_cast<int32_t>(civ3::direct<civ3::engine::surface_text_width>(c,
			civ3::Surface(c, surface), label));
		if (lw > self.widest_label()) self.widest_label() = lw + 2 * part.margin();
	}
	const int32_t widest = self.widest_label();
	self.widest_label() = widest > 10 ? widest : 10;
	part.column_width() = part.text_indent() + 2 * (part.gap() + part.margin()) + self.widest_label() + self.widest_name();
	part.row_height() = static_cast<int32_t>(civ3::direct<civ3::engine::surface_line_height>(c,
		civ3::Surface(c, surface))) + part.gap();
	if ((part.flags() & 2) && part.width()) {
		part.window_width() = part.width();
		part.columns() = divide(c, part.width(), part.column_width());
	} else {
		const int32_t cells = part.column_width() * part.column_count();
		part.window_width() = part.width() > cells ? part.width().get() : cells;
		part.column_width() = divide(c, part.window_width(), part.column_count());
		part.columns() = part.column_count();
	}
	if ((part.flags() & 1) && part.height()) {
		part.window_height() = part.height();
		part.column_rows() = divide(c, part.height(), part.row_height());
		return 0;
	}
	part.window_height() = part.row_height() * part.column_rows() + part.gap();
	return 0;
}
CIV3_ADAPTER(text_field_layout, civ3::ui::text_field_group_layout);

// Its fields made (0x0061f610, `this` the list part; a parent, x, y,
// flags): 3 without a parent. It is laid out, its window made at (x, y) of
// the list part's size, in the parent (with the box flag 0x100000 unless the
// parent has 0x1000), and its surface styled; then, cell by cell, a column
// down a row of them across, each old field deleted and an edit field made
// in the cell right of its label's width (the edit field's text styled and
// its font the part's, its limit and its label's text, its colours from the
// part's, its caret at its text's end, drawn and opened). The window's
// error, 4 where a field is not had, a field's creation's error, or 0.
uint32_t civ3::ui::text_field_group_make(rc::Cpu& c, ListBoxBase base, Window parent, int32_t x, int32_t y, uint32_t flags) {
	if (!parent) return 3;
	const TextFieldGroup self = TextFieldGroup::from_part(base);
	direct<text_field_group_layout>(c, self);
	const ListBoxBase part = self.part();
	const Form form = self.form();
	part.x() = x;
	part.y() = y;
	if (!(parent.flags() & 0x1000)) flags |= 0x100000;
	if (const uint32_t error = civ3::direct<civ3::engine::window_create>(c, civ3::Form(c, form.addr),
		static_cast<int32_t>(u(x)), static_cast<int32_t>(u(y)), static_cast<int32_t>(u(part.window_width())),
		static_cast<int32_t>(u(part.window_height())), 0, flags, civ3::Window(c, parent.addr), civ3::Window(c, 0),
		civ3::engine::WindowFrameMetrics(c, 0)))
		return error;
	style(c, form.surface().addr, part);
	const int32_t name_width = self.widest_name(), gap = part.gap();
	const int32_t left0 = part.text_indent() + 2 * gap + name_width, right0 = part.text_indent() + part.column_width();
	const int32_t top0 = gap >> 1, bottom0 = part.row_height() - gap + (gap >> 1);
	uint32_t k = 0;
	for (int32_t r = 0; r < part.columns(); ++r) {
		const int32_t across = part.column_width() * r;
		const int32_t left = left0 + across, right = right0 + across;
		int32_t top = top0, bottom = bottom0;
		for (int32_t col = 0; col < part.column_rows(); ++col, ++k) {
			if (const TextField old = *self.fields()[k]; old) old.delete_with(c, 1u);
			TextField field(c, direct<crt::operator_new>(c, TextField::size).addr);
			if (field) field = direct<text_field_construct>(c, field);
			self.fields()[k] = field;
			if (!field) return 4;
			if (const uint32_t error = direct<text_field_create>(c, field, u(left), u(top), right - left,
			                                                    u(bottom - top), form.addr, 1))
				return error;
			if (part.flags() & 0x1000) field.flags() |= TextField::masked;
			const Form input(c, field.addr);
			const uint32_t surface = input.surface().addr;
			civ3::direct<civ3::engine::surface_set_style0>(c, civ3::Surface(c, surface), u(part.text_colors()[0]),
				u(part.shadow_colors()[0]), u(part.shadow_dx()[0]), u(part.shadow_dy()[0]));
			civ3::direct<civ3::engine::surface_set_font>(c, civ3::Surface(c, surface),
				civ3::DrawingFont(c, part.fonts()[0]), civ3::DrawingFont(c, part.fonts()[1]),
				civ3::DrawingFont(c, part.fonts()[2]), civ3::DrawingFont(c, 0));
			civ3::direct<civ3::ui::text_field_set_limit>(c, civ3::TextField(c, field.addr), self.limits()[k]);
			direct<text_field_set_text>(c, field, gaddr<int8_t>(self.labels()[k].get()));
			field.background() = static_cast<int32_t>(part.background().get());
			field.frame_light() = static_cast<int32_t>(part.frame_colors()[0].get());
			field.frame_dark() = static_cast<int32_t>(part.frame_colors()[1].get());
			field.frame_width() = part.unknown_b8();
			field.padding() = part.margin();
			field.selection() = 0;
			field.caret() = static_cast<int32_t>(Bytes(field.text()).str().size());
			field.redraw_field(c);
			input.window().open(c, 0);
			top += part.row_height();
			bottom += part.row_height();
		}
	}
	return 0;
}
CIV3_ADAPTER(text_field_make, civ3::ui::text_field_group_make);

// Its paint (0x0061ff50, `this` the form): nothing without a parent.
// The parent becomes window_handling, the parent's surface is copied
// under the group's window, and each cell's name is drawn left in the cell
// before its field.
void civ3::ui::text_field_group_paint(rc::Cpu& c, Form entry) {
	const TextFieldGroup self = TextFieldGroup::from_form(Form(c, entry.addr));
	const Form form = self.form();
	const ListBoxBase part = self.part();
	const Form parent(c, form.window().parent());
	if (!parent) return;
	window_handling(c) = parent.addr;
	const uint32_t surface = form.surface().addr;
	const JglSurface jgl = drawing_surface(c, form.surface());
	const uint32_t h = jgl ? u(jgl.height(c)) : 0;
	const uint32_t w = jgl ? u(jgl.width(c)) : 0;
	civ3::direct<civ3::engine::surface_copy_area>(c, civ3::Surface(c, parent.surface().addr),
		civ3::Surface(c, surface), u(part.x()), u(part.y()), 0, 0, w, h);
	const int32_t left0 = part.text_indent() + part.margin(), right0 = part.column_width() + left0;
	const int32_t top0 = part.gap() >> 1, bottom0 = part.row_height() - part.gap() + top0;
	const NameList list = part.rows();
	seek_last(list);
	// The text draw takes the cell's rectangle from the original's frame.
	const UiRect rect = Frame(c).local<UiRect>(0x20);
	for (int32_t r = 0; r < part.columns(); ++r) {
		const int32_t across = part.column_width() * r;
		rect.left() = left0 + across;
		rect.top() = top0;
		rect.right() = right0 + across;
		rect.bottom() = bottom0;
		for (int32_t col = 0; col < part.column_rows(); ++col) {
			if (const uint32_t name = next_name(c, list)) {
				const uint32_t length = static_cast<uint32_t>(Bytes(c, name).str().size());
				civ3::direct_at<civ3::engine::surface_draw_text_left_in_rect>(c, 0x20, civ3::Surface(c, surface),
					name, civ3::Clip(c, rect.addr), static_cast<int32_t>(length));
			}
			rect.top() += part.row_height();
			rect.bottom() += part.row_height();
		}
	}
}
CIV3_ADAPTER(text_field_paint, civ3::ui::text_field_group_paint);
