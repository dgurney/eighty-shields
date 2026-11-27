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

void set_vtables(TextFieldGroup self) {
	const Form form = self.form();
	const ListBoxBase part = self.part();
	form.window().vtable() = CIV3_VTABLE(text_field_group_form_vtable);
	form.surface().vtable() = CIV3_VTABLE(text_field_group_surface_vtable);
	part.vtable() = CIV3_VTABLE(text_field_group_part_vtable);
	form.vtordisp() = static_cast<int32_t>(civ3::bytes_of(form) - civ3::bytes_of(self.fixed_form()));
	part.vtordisp() = static_cast<int32_t>(civ3::bytes_of(part) - civ3::bytes_of(self.fixed_part()));
}

// The surface's text styles and fonts from the list part's: its normal,
// braced and bracketed styles (each four words, a word apart) and its three
// fonts.
void style(civ3::Surface surface, ListBoxBase part) {
	civ3::engine::surface_set_style0(surface, u(part.text_colors()[0]), u(part.shadow_colors()[0]), u(part.shadow_dx()[0]), u(part.shadow_dy()[0]));
	civ3::engine::surface_set_style_braces(surface, u(part.text_colors()[1]), u(part.shadow_colors()[1]), u(part.shadow_dx()[1]), u(part.shadow_dy()[1]));
	civ3::engine::surface_set_style_brackets(surface, u(part.text_colors()[2]), u(part.shadow_colors()[2]), u(part.shadow_dx()[2]), u(part.shadow_dy()[2]));
	civ3::engine::surface_set_font(surface, civ3::DrawingFont(part.fonts()[0].get()), civ3::DrawingFont(part.fonts()[1].get()), civ3::DrawingFont(part.fonts()[2].get()), civ3::DrawingFont::none());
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
civ3::gaddr<const char> next_name(NameList list) {
	const civ3::gaddr<civ3::NameNode> first = list.first();
	list.advance();
	if (!list.cursor()) return nullptr;
	return (first ? list.current().name().get() : civ3::NameItem::none().name().get()).as<const char>();
}

int32_t divide(int32_t a, int32_t b) {
	if (b == 0 || (a == INT_MIN && b == -1)) civ3::divide_error("text_field_layout");
	return a / b;
}

} // namespace

// Its constructor (0x0061f460): where it is the most derived class (its
// argument), its vbptr and its virtual bases; then its vtables, no fields
// or labels, the limits 10 and its +0x84 from 0x00cc37b8.
TextFieldGroup civ3::ui::text_field_group_construct(TextFieldGroup self, uint32_t most_derived) {
	if (most_derived) {
		self.vbtable() = CIV3_VTABLE(text_field_group_vbtable);
		civ3::engine::form_construct(self.fixed_form());
		list_part_construct(self.fixed_part());
	}
	set_vtables(self);
	for (uint32_t k = 0; k < TextFieldGroup::count; ++k) {
		self.fields()[k] = nullptr;
		self.labels()[k] = nullptr;
		self.limits()[k] = default_limit;
	}
	self.unknown_84() = default_group_state();
	return self;
}
// Each edit field deleted, its limit restored, and each label freed.
void civ3::ui::text_field_group_reset(TextFieldGroup self) {
	for (uint32_t k = 0; k < TextFieldGroup::count; ++k) {
		if (const TextField field = *self.fields()[k]; field) {
			field.delete_with(1u);
			self.fields()[k] = nullptr;
			self.limits()[k] = default_limit;
		}
		if (const gaddr<const char> label = self.labels()[k].get()) {
			crt::free(label.as<void>());
			self.labels()[k] = nullptr;
		}
	}
	self.unknown_84() = default_group_state();
	list_part_reset(self.part());
}
// The destructor is entered at the form.
void civ3::ui::text_field_group_destruct(Form form) {
	const TextFieldGroup self = TextFieldGroup::from_form(form);
	set_vtables(self);
	text_field_group_reset(self);
}
// Add the field's name and copy the initial text when supplied.
uint32_t civ3::ui::text_field_group_add(TextFieldGroup self, gaddr<const char> name, gaddr<const char> label, uint32_t limit) {
	const NameList list = self.part().rows();
	const uint32_t n = u(list.count());
	if (n == TextFieldGroup::count) return 1;
	if (label) {
		if (const gaddr<const char> old = self.labels()[n].get()) crt::free(old.as<void>());
		const Bytes initial(label);
		const uint32_t size = static_cast<uint32_t>(initial.str().size()) + 1;
		const gaddr<void> copy = crt::malloc(size);
		self.labels()[n].set(copy.as<const char>());
		if (!copy) return 4;
		const Bytes destination(copy);
		destination.at<uint8_t>(0) = 0;
		destination.copy_forward(initial, static_cast<uint32_t>(initial.str().size()) + 1);
	}
	list.name().set(name.as<int8_t>());
	list.unknown_20() = 0;
	list.tag() = 0;
	if (civ3::ui::name_list_add(list, static_cast<int32_t>(n))) return 4;
	self.limits()[n] = limit;
	return 0;
}
// Its layout (0x0061fc60): 7 without rows. Its surface gets the list
// part's styles and fonts; its columns are its rows, at most its +0x54;
// the widest name and label (the label's with the part's gap on each side,
// 10 at least) give its cells' width, a line and the gap their height; its
// size then gives the cells' count across and down, or the cells its size.
uint32_t civ3::ui::text_field_group_layout(TextFieldGroup self) {
	const ListBoxBase part = self.part();
	const NameList list = part.rows();
	if (!list.count()) return 7;
	const civ3::Surface surface = self.form().surface();
	style(surface, part);
	part.column_rows() = list.count() < part.most_column_rows() ? list.count().get() : part.most_column_rows().get();
	seek_last(list);
	self.widest_name() = 0;
	self.widest_label() = 0;
	const int32_t n = list.count();
	for (int32_t k = 0; k < n; ++k) {
		const gaddr<const char> name = next_name(list);
		const int32_t width = static_cast<int32_t>(civ3::engine::surface_text_width(surface, name));
		if (width > self.widest_name()) self.widest_name() = width;
		const gaddr<const char> label = self.labels()[u(k)].get();
		const int32_t lw = static_cast<int32_t>(civ3::engine::surface_text_width(surface, label));
		if (lw > self.widest_label()) self.widest_label() = lw + 2 * part.margin();
	}
	const int32_t widest = self.widest_label();
	self.widest_label() = widest > 10 ? widest : 10;
	part.column_width() = part.text_indent() + 2 * (part.gap() + part.margin()) + self.widest_label() + self.widest_name();
	part.row_height() = static_cast<int32_t>(civ3::engine::surface_line_height(surface)) + part.gap();
	if ((part.flags() & 2) && part.width()) {
		part.window_width() = part.width();
		part.columns() = divide(part.width(), part.column_width());
	} else {
		const int32_t cells = part.column_width() * part.column_count();
		part.window_width() = part.width() > cells ? part.width().get() : cells;
		part.column_width() = divide(part.window_width(), part.column_count());
		part.columns() = part.column_count();
	}
	if ((part.flags() & 1) && part.height()) {
		part.window_height() = part.height();
		part.column_rows() = divide(part.height(), part.row_height());
		return 0;
	}
	part.window_height() = part.row_height() * part.column_rows() + part.gap();
	return 0;
}
// Its fields made (0x0061f610, `this` the list part; a parent, x, y,
// flags): 3 without a parent. It is laid out, its window made at (x, y) of
// the list part's size, in the parent (with the box flag 0x100000 unless the
// parent has 0x1000), and its surface styled; then, cell by cell, a column
// down a row of them across, each old field deleted and an edit field made
// in the cell right of its label's width (the edit field's text styled and
// its font the part's, its limit and its label's text, its colours from the
// part's, its caret at its text's end, drawn and opened). The window's
// error, 4 where a field is not had, a field's creation's error, or 0.
uint32_t civ3::ui::text_field_group_make(ListBoxBase base, Window parent, int32_t x, int32_t y, uint32_t flags) {
	if (!parent) return 3;
	const TextFieldGroup self = TextFieldGroup::from_part(base);
	text_field_group_layout(self);
	const ListBoxBase part = self.part();
	const Form form = self.form();
	part.x() = x;
	part.y() = y;
	if (!(parent.flags() & 0x1000)) flags |= 0x100000;
	if (const uint32_t error = civ3::engine::window_create(form, static_cast<int32_t>(u(x)), static_cast<int32_t>(u(y)), static_cast<int32_t>(u(part.window_width())), static_cast<int32_t>(u(part.window_height())), nullptr, flags, parent, civ3::Window::none(), civ3::engine::WindowFrameMetrics::none()))
		return error;
	style(form.surface(), part);
	const int32_t name_width = self.widest_name(), gap = part.gap();
	const int32_t left0 = part.text_indent() + 2 * gap + name_width, right0 = part.text_indent() + part.column_width();
	const int32_t top0 = gap >> 1, bottom0 = part.row_height() - gap + (gap >> 1);
	uint32_t k = 0;
	for (int32_t r = 0; r < part.columns(); ++r) {
		const int32_t across = part.column_width() * r;
		const int32_t left = left0 + across, right = right0 + across;
		int32_t top = top0, bottom = bottom0;
		for (int32_t col = 0; col < part.column_rows(); ++col, ++k) {
			if (const TextField old = *self.fields()[k]; old) old.delete_with(1u);
			TextField field = TextField(crt::operator_new(TextField::size).as<TextField>());
			if (field) field = text_field_construct(field);
			self.fields()[k] = field;
			if (!field) return 4;
			if (const uint32_t error = text_field_create(field, u(left), u(top), right - left, u(bottom - top), form.as<Window>(), 1))
				return error;
			if (part.flags() & 0x1000) field.flags() |= TextField::masked;
			const Form input = field.as<Form>();
			const civ3::Surface surface = input.surface();
			civ3::engine::surface_set_style0(surface, u(part.text_colors()[0]), u(part.shadow_colors()[0]), u(part.shadow_dx()[0]), u(part.shadow_dy()[0]));
			civ3::engine::surface_set_font(surface, civ3::DrawingFont(part.fonts()[0]), civ3::DrawingFont(part.fonts()[1]), civ3::DrawingFont(part.fonts()[2]), civ3::DrawingFont::none());
			civ3::ui::text_field_set_limit(field, self.limits()[k]);
			text_field_set_text(field, self.labels()[k].get().as<int8_t>());
			field.background() = static_cast<int32_t>(part.background().get());
			field.frame_light() = static_cast<int32_t>(part.frame_colors()[0].get());
			field.frame_dark() = static_cast<int32_t>(part.frame_colors()[1].get());
			field.frame_width() = part.unknown_b8();
			field.padding() = part.margin();
			field.selection() = 0;
			field.caret() = static_cast<int32_t>(Bytes(field.text()).str().size());
			field.redraw_field();
			input.window().open(0);
			top += part.row_height();
			bottom += part.row_height();
		}
	}
	return 0;
}
// Its paint (0x0061ff50, `this` the form): nothing without a parent.
// The parent becomes window_handling, the parent's surface is copied
// under the group's window, and each cell's name is drawn left in the cell
// before its field.
void civ3::ui::text_field_group_paint(Form entry) {
	const TextFieldGroup self = TextFieldGroup::from_form(entry);
	const Form form = self.form();
	const ListBoxBase part = self.part();
	const Form parent = *form.window().parent();
	if (!parent) return;
	window_handling() = parent.as<Window>().ptr();
	const civ3::Surface surface = form.surface();
	const JglSurface jgl = drawing_surface(form.surface());
	const uint32_t h = jgl ? u(jgl.height()) : 0;
	const uint32_t w = jgl ? u(jgl.width()) : 0;
	civ3::engine::surface_copy_area(parent.surface(), surface, u(part.x()), u(part.y()), 0, 0, w, h);
	const int32_t left0 = part.text_indent() + part.margin(), right0 = part.column_width() + left0;
	const int32_t top0 = part.gap() >> 1, bottom0 = part.row_height() - part.gap() + top0;
	const NameList list = part.rows();
	seek_last(list);
	// The text draw takes the cell's rectangle from the original's frame.
	civ3::storage_t<UiRect> rect_storage{};
	const UiRect rect = civ3::local_view<UiRect>(rect_storage);
	for (int32_t r = 0; r < part.columns(); ++r) {
		const int32_t across = part.column_width() * r;
		rect.left() = left0 + across;
		rect.top() = top0;
		rect.right() = right0 + across;
		rect.bottom() = bottom0;
		for (int32_t col = 0; col < part.column_rows(); ++col) {
			if (const gaddr<const char> name = next_name(list)) {
				const uint32_t length = static_cast<uint32_t>(Bytes(name).str().size());
				civ3::engine::surface_draw_text_left_in_rect(surface, name, rect.as<civ3::Clip>(), static_cast<int32_t>(length));
			}
			rect.top() += part.row_height();
			rect.bottom() += part.row_height();
		}
	}
}
