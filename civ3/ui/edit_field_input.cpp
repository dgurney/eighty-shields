#include "civ3/engine/window_state.h"
// The edit field's input: its characters, with the clipboard's copy, cut and
// paste; its keys, which move the caret and delete; the mouse's press,
// release and moves; and the two helpers they share, whether the caret fits
// a field of one line and the offset under a point. The clipboard and the
// keyboard's state come from the platform.
#include "platform/input.h"
#include "civ3/engine/native/text_markup.h"
#include "civ3/ui/controls.h"
#include "platform/clipboard.h"
#include "platform/dialog.h"
#include "civ3/guest/bytes.h"
#include "civ3/guest/override.h"
#include "civ3/ui/edit_field.h"
#include "civ3/ui/scroll_bar.h"

#include <algorithm>
#include <cstring>
#include <string>


namespace {

using civ3::TextField;
using civ3::gaddr;
namespace ef = civ3::edit_field;

uint32_t u(int32_t v) { return static_cast<uint32_t>(v); }
int32_t s32(uint32_t v) { return static_cast<int32_t>(v); }

int32_t length_at(rc::Cpu& c, gaddr<int8_t> text) { return static_cast<int32_t>(civ3::Bytes(c, text).str().size()); }
// The C runtime's memmove of `from`'s string and its NUL to `to`.
void move_string(rc::Cpu& c, gaddr<int8_t> to, gaddr<int8_t> from) {
	civ3::Bytes(c, to).strcpy(civ3::Bytes(c, from));
}

void redraw(rc::Cpu& c, TextField f) { f.redraw_field(c); }
int32_t beep(rc::Cpu& c) {
	platform::dialog::beep(c, 0);
	return 1;
}

// The selection deleted, the text from its end moved to its start; the
// caret where the selection started, or (`keep_caret`) where it was.
void delete_selection(rc::Cpu& c, TextField f, int32_t lead) {
	const gaddr<int8_t> text = f.text().get();
	const int32_t anchor = f.selection(), caret = f.caret();
	if (anchor < caret) {
		move_string(c, text + u(anchor), text + u(caret));
		f.caret() = anchor + lead;
	} else {
		move_string(c, text + u(caret), text + u(anchor));
		f.caret() = caret + lead;
	}
}

// A field of one line scrolled until its caret fits.
void scroll_to_caret(rc::Cpu& c, TextField f) {
	while (!civ3::direct<civ3::ui::edit_field_caret_fits>(c, f)) f.first_shown() += 1;
}

// The characters of the numeric keypad's keys (VK_MULTIPLY to VK_DIVIDE,
// but VK_SEPARATOR) for a key without a character, and its digits'
// (VK_NUMPAD0 to VK_NUMPAD9).
int32_t keypad(uint32_t key) {
	switch (key) {
	case 0x6a: return '*';
	case 0x6b: return '+';
	case 0x6d: return '-';
	case 0x6e: return '.';
	case 0x6f: return '/';
	default: return 0x60 <= s32(key) && s32(key) <= 0x69 ? s32(key) - 0x30 : -1;
	}
}

// The keys' flags in the key's word above its virtual key.
constexpr uint32_t shift_flag = 0x10000, control_flag = 0x20000;

} // namespace

// Whether its caret fits a field of one line (0x00625aa0): the width of its
// text (or its asterisks, from their start) from its first character shown
// to its caret is less than its jgl surface's less its padding each side.
bool civ3::ui::edit_field_caret_fits(rc::Cpu& c, TextField f) {
	constexpr uint32_t depth = 0x110;
	civ3::storage_t<char[ef::mask_size]> buffer_storage{};
	const gaddr<char> buffer = civ3::local_view<char[ef::mask_size]>(buffer_storage).ptr();
	const civ3::Surface surface = f.form().surface();
	if (ef::masked(f)) ef::mask(c, f, buffer.as<char>());
	const int32_t room = ef::surface_width(c, surface, depth);
	const gaddr<int8_t> from = ef::masked(f) ? buffer.as<int8_t>() : f.text().get() + f.first_shown().get();
	const int32_t width = s32(civ3::direct_at<civ3::engine::surface_text_width_n>(c, depth,
		surface, from.as<const char>(), u(f.caret() - f.first_shown())));
	return width < room - 2 * f.padding();
}
CIV3_ADAPTER(edit_field_caret_fits, civ3::ui::edit_field_caret_fits);

// The offset of its text under (x, y) (0x00625bc0), the point kept inside
// its jgl surface, from the starts of its lines (or, given none, its own
// wrap's) and their count: in a field of one line, past its padding, the
// first character at least as wide as the point is, one less before the
// caret, or (left of the padding) one character less shown and the first;
// in one of several lines, the same along the line under the point (the
// line's start left of the padding), -1 for none.
int32_t civ3::ui::edit_field_hit(rc::Cpu& c, TextField f, int32_t input_x, int32_t input_y,
	gaddr<gaddr<const char>> lines, int32_t input_count_slot) {
	int32_t input_x_slot_storage = input_x;
	constexpr uint32_t depth = 0x1114;
	gaddr<const char> line_storage[ef::line_capacity]{};
	civ3::storage_t<char[ef::mask_size]> buffer_storage{};
	const gaddr<char> buffer = civ3::local_view<char[ef::mask_size]>(buffer_storage).ptr();
	const Local<int32_t> x_slot = civ3::local_view<int32_t>(input_x_slot_storage), count_slot = civ3::local_view<int32_t>(input_count_slot);
	const civ3::Surface surface = f.form().surface();
	// The point kept in the surface, the original keeping x in its slot.
	int32_t x = input_x > 0 ? input_x : 0;
	x_slot.set(x);
	if (x >= ef::surface_width(c, surface, depth) - 1) {
		x = ef::surface_width(c, surface, depth) - 1;
		x_slot.set(x);
	}
	int32_t y = input_y > 0 ? input_y : 0;
	if (y >= ef::surface_height(c, surface, depth) - 1) y = ef::surface_height(c, surface, depth) - 1;
	const auto lines_shown = [&] {
		const int32_t height = ef::surface_height(c, surface, depth);
		return ef::divide(c, height, ef::line_height(c, f, depth), "edit_field_hit");
	};
	const auto along = [&](gaddr<int8_t> from) {
		const int32_t n = length_at(c, from);
		int32_t k = 0;
		while (k < n) {
			if (s32(civ3::direct_at<civ3::engine::surface_text_width_n>(c, depth, surface, from.as<const char>(),
				u(k))) >= x) break;
			++k;
		}
		return k;
	};
	if (lines_shown() < 1 || lines_shown() <= 1) {
		if (x < f.padding()) {
			if (f.first_shown() != 0) f.first_shown() -= 1;
			return f.first_shown();
		}
		x -= f.padding();
		x_slot.set(x);
		gaddr<int8_t> from = f.text().get() + u(f.first_shown());
		if (ef::masked(f)) {
			ef::mask(c, f, buffer.as<char>());
			from = buffer.as<int8_t>();
		}
		if (!Bytes(c, from).at<uint8_t>(0)) return 0;
		const int32_t k = along(from);
		return k < f.caret() ? f.first_shown() + k - 1 : f.first_shown() + k;
	}
	if (!lines) {
		lines = local_view<gaddr<const char>[ef::line_capacity]>(line_storage).ptr();
		civ3::direct_at<edit_field_wrap>(c, depth, f, lines, count_slot.ptr());
	}
	const int32_t row = ef::divide(c, y, ef::line_height(c, f, depth), "edit_field_hit") +
	                    f.scroll_bar().position();
	if (row >= count_slot.get()) return -1;
	const gaddr<const char> start = elements(c, lines)[u(row)].get();
	if (x < f.padding()) return start.as<int8_t>() - f.text().get();
	x -= f.padding();
	x_slot.set(x);
	return along(start.as<int8_t>()) + (start.as<int8_t>() - f.text().get());
}
CIV3_ADAPTER(edit_field_hit, civ3::ui::edit_field_hit);

// A character (slot 0x8c, 0x00624b50; `ch`, or 0 for a key without one,
// and its key): in a field of one line, Ctrl+C and Ctrl+X copy the
// selection to the clipboard (X then deletes it) and Ctrl+V pastes the
// clipboard's text over it, up to the field's limit; else the character,
// or a key of the numeric keypad's, replaces the selection or goes in at
// the caret, below 255 characters and the limit. 1 for a key it takes, 0
// for the control characters and the others.
int32_t civ3::ui::edit_field_character(rc::Cpu& c, TextField f, int32_t ch, uint32_t key) {
	constexpr uint32_t depth = 0x118;
	const int32_t rows = ef::rows(c, f, depth, "edit_field_character");
	const gaddr<int8_t> text = f.text().get();
	if (rows <= 1 && (key & control_flag)) {
		key &= ~control_flag;
		if (key == 'C' || key == 'X') {
			if (f.caret() == f.selection()) return 1;
			const int32_t first = std::min(f.caret().get(), f.selection().get());
			const int32_t last = std::max(f.caret().get(), f.selection().get());
			const Bytes bytes(c, text + u(first));
			const std::string_view selection(reinterpret_cast<const char*>(bytes.contiguous_data()),
				static_cast<size_t>(last - first));
			if (!platform::clipboard::set(c, selection) || key != 'X') return 1;
			const int32_t anchor = f.selection(), caret = f.caret();
			if (anchor < caret) {
				move_string(c, text + u(anchor), text + u(caret));
				f.caret() = f.selection();
			} else {
				move_string(c, text + u(caret), text + u(anchor));
				f.selection() = f.caret();
			}
			f.changed() = 1;
			redraw(c, f);
			return 1;
		}
		if (key == 'V') {
			const bool opened = platform::clipboard::read(c, [&](std::string_view pasted) {
				// What follows the selection (or the caret), which the paste
				// goes before.
				std::string tail;
				const int32_t anchor = f.selection(), caret = f.caret();
				bool full = false;
				if (anchor != caret) {
					tail = Bytes(c, text + u(anchor > caret ? anchor : caret)).str();
					Bytes(c, text).at<uint8_t>(u(anchor < caret ? anchor : caret)) = 0;
				} else if (length_at(c, text) == s32(f.length().get())) {
					full = true;
					civ3::platform_at<platform::dialog::beep>(c, depth, 0u);
				} else {
					tail = Bytes(c, text + u(caret)).str();
					Bytes(c, text).at<uint8_t>(u(caret)) = 0;
				}
				if (!full) {
					// The runtime's strncat of each, up to the limit.
					const auto append = [&](const char* from) {
						const int32_t room = s32(f.length().get()) - length_at(c, text);
						const gaddr<int8_t> end = text + u(length_at(c, text));
						const size_t n = std::min(std::strlen(from), static_cast<size_t>(static_cast<uint32_t>(room)));
						const Bytes output(c, end);
						output.copy(from, n);
						output.at<uint8_t>(static_cast<uint32_t>(n)) = 0;
					};
					append(std::string(pasted).c_str());
					append(tail.c_str());
					f.changed() = 1;
					f.caret() = length_at(c, text) - static_cast<int32_t>(tail.size());
					f.selection() = f.caret();
				}
			});
			if (!opened) return 1;
			if (f.changed()) redraw(c, f);
			return 1;
		}
	}
	if (ch == 0) {
		ch = keypad(key);
		if (ch < 0) return 0;
	} else if (ch >= 0 && ch < 0x20) {
		return 0;
	}
	if (length_at(c, text) == s32(f.length().get()) && f.selection() == f.caret()) return beep(c);
	const int32_t anchor = f.selection(), caret = f.caret();
	if (anchor != caret) {
		const int32_t from = anchor < caret ? anchor : caret, to = anchor < caret ? caret : anchor;
		Bytes(c, text).at<uint8_t>(u(from)) = static_cast<uint8_t>(ch);
		if (to - from > 1) move_string(c, text + u(from) + 1, text + u(to));
		f.caret() = from + 1;
		f.selection() = from + 1;
	} else {
		if (length_at(c, text) == 0xff) return beep(c);
		const gaddr<int8_t> at = text + u(caret);
		if (Bytes(c, at).at<uint8_t>(0)) move_string(c, at + 1, at);
		else Bytes(c, at).at<uint8_t>(1) = 0;
		Bytes(c, text).at<uint8_t>(u(f.caret())) = static_cast<uint8_t>(ch);
		f.caret() += 1;
		f.selection() += 1;
		if (rows <= 1) scroll_to_caret(c, f);
	}
	f.changed() = 1;
	redraw(c, f);
	return 1;
}
CIV3_ADAPTER(edit_field_character, civ3::ui::edit_field_character);

// A key (slot 0x90, 0x006250f0; its virtual key, 0x10000 with Shift and
// 0x20000 with Ctrl, which it keeps as its modifiers): Backspace and Delete
// (without modifiers), Home and End, and the arrows (Ctrl+Left and
// Ctrl+Right by words, Shift keeping the selection's start; Up and Down in
// a field of several lines). 1 for a key it takes, 0 for the others, Tab
// and the numeric keypad's among them.
int32_t civ3::ui::edit_field_key(rc::Cpu& c, TextField f, uint32_t key) {
	constexpr uint32_t depth = 0x101c;

	switch (key) {
	case 9: case 0x6a: case 0x6b: case 0x6d: case 0x6e: case 0x6f: return 0;
	default: break;
	}
	if (0x60 <= s32(key) && s32(key) <= 0x69) return 0;
	const int32_t rows = ef::rows(c, f, depth, "edit_field_key");
	f.modifiers() = 0;
	if (key & shift_flag) f.modifiers() = TextField::shift;
	if (key & control_flag) f.modifiers() |= TextField::control;
	const bool shift = f.modifiers() & TextField::shift;
	const auto done = [&](bool changed) {
		if (changed) f.changed() = 1;
		redraw(c, f);
		return 1;
	};
	const auto follow = [&] {
		if (!(f.modifiers() & TextField::shift)) f.selection() = f.caret();
	};
	const auto keep_shown = [&] {
		if (rows <= 1 && f.caret() < f.first_shown()) f.first_shown() = f.caret();
	};
	const gaddr<int8_t> text = f.text().get();
	switch (key & 0xffff) {
	case 8: { // Backspace
		if (f.modifiers()) return beep(c);
		if (f.selection() != f.caret()) {
			delete_selection(c, f, 1);
		} else {
			if (f.caret() == 0) return beep(c);
			const gaddr<int8_t> at = text + u(f.caret());
			if (Bytes(c, at).at<uint8_t>(0)) move_string(c, at - 1, at);
			else Bytes(c, at - 1).at<uint8_t>(0) = 0;
		}
		f.caret() -= 1;
		f.selection() = f.caret();
		keep_shown();
		return done(true);
	}
	case 0x23: { // End: a field of one line shows as much before it as fits
		const int32_t n = length_at(c, text);
		f.caret() = n;
		if (!shift) f.selection() = n;
		gaddr<int8_t> from = text + u(n);
		while (from > f.text().get()) {
			const int32_t room = ef::surface_width(c, ef::surface(f), depth);
			const int32_t width = s32(civ3::direct_at<civ3::engine::surface_text_width>(c, depth,
				ef::surface(f), from.as<const char>()));
			if (width >= room - 2 * f.padding()) break;
			from -= 1;
		}
		if (from != f.text().get()) from += 1;
		f.first_shown() = rows <= 1 ? from - f.text().get() : f.scroll_bar().maximum().get();
		return done(true);
	}
	case 0x24: // Home
		f.caret() = 0;
		if (!shift) f.selection() = 0;
		f.first_shown() = 0;
		return done(false);
	case 0x25: { // Left, by a word with Ctrl
		const int32_t caret = f.caret();
		if (caret == 0) {
			if (shift) return 1;
			f.selection() = 0;
			return done(true);
		}
		int32_t step = 1;
		if (f.modifiers() & TextField::control) {
			const gaddr<int8_t> at = text + u(caret);
			if (Bytes(c, at - 1).at<uint8_t>(0) != ' ') {
				gaddr<int8_t> back = at - 1;
				while (back > text && Bytes(c, back).at<uint8_t>(0) != ' ') back -= 1;
				step = back ? at - back : caret;
			}
		}
		f.caret() = caret - step;
		keep_shown();
		follow();
		return done(true);
	}
	case 0x27: { // Right, by a word with Ctrl; past the end it adds a space
		int32_t step = 1;
		if ((f.modifiers() & TextField::control) && Bytes(c, text).at<uint8_t>(u(f.caret())) != ' ') {
			const auto suffix = Bytes(c, text + u(f.caret())).str();
			const size_t space = suffix.find(' ');
			step = static_cast<int32_t>(space == std::string_view::npos ? suffix.size() : space + 1);
		}
		f.caret() += step;
		if (f.caret() > s32(f.length().get())) f.caret() = s32(f.length().get());
		const gaddr<int8_t> before = f.text().get() + u(f.caret()) - 1;
		if (!Bytes(c, before).at<uint8_t>(0)) {
			if (length_at(c, f.text().get()) == s32(f.length().get())) return beep(c);
			Bytes(c, before).at<uint8_t>(0) = ' ';
			Bytes(f.text()).at<uint8_t>(u(f.caret())) = 0;
		}
		if (rows <= 1) scroll_to_caret(c, f);
		follow();
		return done(true);
	}
	case 0x26: case 0x28: { // Up and Down: the offset a line above or below
		if (rows <= 1) return 0;
		civ3::storage_t<int32_t> count_storage{};
		civ3::storage_t<int32_t> y_at_storage{};
		const Local<int32_t> y_at = civ3::local_view<int32_t>(y_at_storage), count = civ3::local_view<int32_t>(count_storage);
		civ3::storage_t<int32_t> x_at_storage{};
		const Local<int32_t> x_at = civ3::local_view<int32_t>(x_at_storage);
		civ3::storage_t<gaddr<const char>[ef::line_capacity]> lines_storage{};
		const gaddr<gaddr<const char>> lines(civ3::local_view<gaddr<const char>[ef::line_capacity]>(lines_storage).ptr());
		civ3::direct_at<edit_field_wrap>(c, depth, f, lines, count.ptr());
		civ3::direct_at<edit_field_caret_point>(c, depth, f, lines, count.get(), f.caret().get(), x_at.ptr(), y_at.ptr());
		const int32_t line_height = ef::line_height(c, f, depth);
		const int32_t y = y_at.get() + ((key & 0xffff) == 0x26 ? -line_height : line_height);
		if (y < 0) return 1;
		const int32_t at = civ3::direct_at<civ3::ui::edit_field_hit>(c, depth, f,
			x_at.get(), y, lines, count.get());
		if (at < 0) return 1;
		f.caret() = at;
		follow();
		return done(true);
	}
	case 0x2e: { // Delete
		if (f.modifiers()) return beep(c);
		if (f.selection() != f.caret()) {
			delete_selection(c, f, 0);
		} else {
			const gaddr<int8_t> at = text + u(f.caret());
			if (!Bytes(c, at).at<uint8_t>(0)) return beep(c);
			move_string(c, at, at + 1);
		}
		f.selection() = f.caret();
		keep_shown();
		return done(false);
	}
	default: return 0;
	}
}
CIV3_ADAPTER(edit_field_key, civ3::ui::edit_field_key);

namespace {

using civ3::engine::window_system;

// The caret to the offset under (x, y), where there is one: the hit test
// called from `depth` below the entry esp, the registers the original
// saved first (its line starts in a masked field point into its wrap's
// local, which the caret then holds an offset to).
void caret_to(rc::Cpu& c, TextField f, int32_t x, int32_t y, uint32_t depth) {
	const int32_t old = f.caret();
	f.caret() = civ3::direct_at<civ3::ui::edit_field_hit>(c, depth, f,
		x, y, civ3::gaddr<civ3::gaddr<const char>>(nullptr), 1);
	if (f.caret() < 0) f.caret() = old;
}

} // namespace

// The mouse's press (slot 0x78, 0x00625900; at x, y): the field holds the
// input where nothing does, and the caret goes to the point, the selection
// with it but with Shift held.
void civ3::ui::edit_field_press(rc::Cpu& c, TextField f, int32_t x, int32_t y) {
	if (!window_system(c).input_holder().get()) {
		window_system(c).input_holder().set(f.form().window());
		window_system(c).secondary_input_holder() = nullptr;
	}
	caret_to(c, f, x, y, 8);
	if (!(platform::input::asynchronous_key_state(c, 0x10) & 0x8000)) f.selection() = f.caret();
	redraw(c, f);
}
CIV3_ADAPTER(edit_field_press, civ3::ui::edit_field_press);

// Its release (slot 0x7c, 0x00625970): the input let go where the field
// holds it (told with its slot 0x10), and the caret to the point.
void civ3::ui::edit_field_release(rc::Cpu& c, TextField f, int32_t x, int32_t y) {
	if (civ3::same_place(window_system(c).input_holder().get(), f)) {
		window_system(c).input_holder() = nullptr;
		f.form().window().released(c);
	}
	if (civ3::same_place(window_system(c).secondary_input_holder().get(), f)) window_system(c).secondary_input_holder() = nullptr;
	caret_to(c, f, x, y, 8);
	redraw(c, f);
}
CIV3_ADAPTER(edit_field_release, civ3::ui::edit_field_release);

// The mouse's move while the field holds it (slot 0x6c, 0x006259e0): the
// caret to the point, and above or below the field its scroll bar (where
// shown) a line on.
void civ3::ui::edit_field_mouse_move(rc::Cpu& c, TextField f, int32_t x, int32_t y) {
	const gaddr<civ3::Window> input = window_system(c).input_holder().get(), input2 = window_system(c).secondary_input_holder().get();
	if (!civ3::same_place(input, f) && (!civ3::same_place(input2, f) || !input || !input2)) return;
	caret_to(c, f, x, y, 0xc);
	const civ3::ScrollBar scroll = f.scroll_bar();
	if (civ3::direct<civ3::engine::window_shown>(c, scroll.as<civ3::Window>())) {
		const int32_t first = scroll.position();
		if (y < 0 && first != 0) {
			civ3::direct<civ3::ui::scroll_bar_set_position>(c, scroll, first - 1);
		} else if (y > ef::surface_height(c, ef::surface(f), 0)) {
			civ3::direct<civ3::ui::scroll_bar_set_position>(c, scroll, scroll.position() + 1);
		}
	}
	redraw(c, f);
}
CIV3_ADAPTER(edit_field_mouse_move, civ3::ui::edit_field_mouse_move);
