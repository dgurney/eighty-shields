// The edit field's small methods and the text field group's accessors
// (docs/re/engine-controls.md, "The edit field" and "The text field
// group"): the field's limit, its line under an offset, its redraws and
// its caret's blink; the group's fields' texts, limits and labels.
#include "civ3/crt/runtime.h"
#include "civ3/override.h"
#include "civ3/ui/text_field.h"

#include <cstring>

namespace {

using civ3::TextField;

// The group of up to ten labelled fields (constructor 0x0061f460): its
// fields at +4, their labels (blocks of the heap) at +0x2c and their
// limits at +0x54.
constexpr uint32_t group_parts = 0x4, group_labels = 0x2c, group_limits = 0x54, group_size = 10;

// The caret's blink, which its timer turns over (0 or 1).
constexpr uint32_t field_blink = 0x1970;
// The first of its lines it shows.
constexpr uint32_t field_first_line = 0xb00;

uint32_t redraw(rc::Cpu& c, uint32_t field) { return civ3::call_virtual(c, field, TextField::redraw); }

} // namespace

// The field's limit set to `limit` characters: a new buffer of the limit
// and a byte, where the old one's first min(old limit, limit) + 1 bytes are
// copied (cutting a longer text without its NUL) before it is freed.
CIV3_THISCALL(text_field_set_limit, 1) {
	const TextField f(c, c.ecx);
	const uint32_t limit = A(0), old_limit = f.length();
	if (limit == old_limit) return limit;
	const uint32_t old = f.text().get();
	f.length() = limit;
	const uint32_t buffer = civ3::direct<civ3::crt::malloc>(c, limit + 1).addr;
	f.text().set(buffer);
	rc::wr8(c.mem, buffer, 0);
	if (!old) {
		rc::wr8(c.mem, f.text().get(), 0);
		return f.text().get();
	}
	const uint32_t kept = static_cast<int32_t>(old_limit) < static_cast<int32_t>(f.length().get())
	                          ? old_limit : f.length().get();
	civ3::copy_forward(c, f.text().get(), old, kept + 1);
	civ3::direct<civ3::crt::free>(c, civ3::gaddr<void>(old));
	return c.eax;
}

// The index, from the first line shown, of the line of `starts` (`count`
// of them, pointers into the text, ascending) that the text's `offset` is
// in, less one: the first start past it, counted from 0.
CIV3_THISCALL(text_field_line_at, 3) {
	const TextField f(c, c.ecx);
	const uint32_t at = f.text().get() + A(0), starts = A(1);
	const int32_t count = static_cast<int32_t>(A(2));
	int32_t k = 0;
	while (k < count && rc::rd32(c.mem, starts + 4 * static_cast<uint32_t>(k)) <= at) ++k;
	return static_cast<uint32_t>(k - static_cast<int32_t>(rc::rd32(c.mem, f.addr + field_first_line)) - 1);
}

// The field redrawn, for its vtable's slot that takes two arguments.
CIV3_THISCALL(text_field_redraw_2, 2) { return redraw(c, c.ecx); }

// Its caret's timer: the blink turned over and the field redrawn.
CIV3_CDECL(text_field_blink) {
	const uint32_t field = A(0);
	rc::wr32(c.mem, field + field_blink, rc::rd32(c.mem, field + field_blink) == 0);
	return redraw(c, field);
}

// The text of the group's field `index`, or 0 for none.
CIV3_THISCALL(popup_choices_value, 1) {
	const uint32_t part = rc::rd32(c.mem, c.ecx + group_parts + 4 * A(0));
	return part ? TextField(c, part).text().get() : 0;
}

// The limit of every field of the group.
CIV3_THISCALL(text_field_group_set_limits, 1) {
	for (uint32_t k = 0; k < group_size; ++k) rc::wr32(c.mem, c.ecx + group_limits + 4 * k, A(0));
	return A(0);
}

// The label of the group's field `index`: a copy of `text`, or (`text`
// null) the old one emptied. 0, or 4 where the copy's block is not had.
CIV3_THISCALL(text_field_group_set_label, 2) {
	const uint32_t self = c.ecx, text = A(0), slot = self + group_labels + 4 * A(1);
	if (!text) {
		if (const uint32_t label = rc::rd32(c.mem, slot)) rc::wr8(c.mem, label, 0);
		return 0;
	}
	if (const uint32_t old = rc::rd32(c.mem, slot)) civ3::direct<civ3::crt::free>(c, civ3::gaddr<void>(old));
	const uint32_t n = static_cast<uint32_t>(std::strlen(civ3::ptr(c, text))) + 1;
	const uint32_t label = civ3::direct<civ3::crt::malloc>(c, n).addr;
	rc::wr32(c.mem, slot, label);
	if (!label) return 4;
	civ3::copy_forward(c, label, text, n);
	return 0;
}
