#include "civ3/engine/window_state.h"
#include "civ3/engine/state.h"
// The edit field's input: its characters, with the clipboard's copy, cut and
// paste; its keys, which move the caret and delete; the mouse's press,
// release and moves; and the two helpers they share, whether the caret fits
// a field of one line and the offset under a point. The clipboard and the
// keyboard's state come from the platform.
#include "platform/input.h"
#include "civ3/engine/text.h"
#include "civ3/ui/controls.h"
#include "platform/clipboard.h"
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

int32_t length_at(gaddr<int8_t> text) { return static_cast<int32_t>(civ3::Bytes(text).str().size()); }
// The C runtime's memmove of `from`'s string and its NUL to `to`.
void move_string(gaddr<int8_t> to, gaddr<int8_t> from) {
	civ3::Bytes(to).strcpy(civ3::Bytes(from));
}

void redraw(TextField f) { f.redraw_field(); }
// A refused edit: the original's MessageBeep(0), a sound the remaster
// leaves out, then 1.
int32_t beep() { return 1; }

// The selection deleted, the text from its end moved to its start; the
// caret where the selection started, or (`keep_caret`) where it was.
void delete_selection(TextField f, int32_t lead) {
	const gaddr<int8_t> text = f.text().get();
	const int32_t anchor = f.selection(), caret = f.caret();
	if (anchor < caret) {
		move_string(text + static_cast<uint32_t>(anchor), text + static_cast<uint32_t>(caret));
		f.caret() = anchor + lead;
	} else {
		move_string(text + static_cast<uint32_t>(caret), text + static_cast<uint32_t>(anchor));
		f.caret() = caret + lead;
	}
}

// A field of one line scrolled until its caret fits.
void scroll_to_caret(TextField f) {
	while (!civ3::ui::edit_field_caret_fits(f)) f.first_shown() += 1;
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
	default: return 0x60 <= static_cast<int32_t>(key) && static_cast<int32_t>(key) <= 0x69 ? static_cast<int32_t>(key) - 0x30 : -1;
	}
}

// The keys' flags in the key's word above its virtual key.
constexpr uint32_t shift_flag = 0x10000, control_flag = 0x20000;

} // namespace

// Whether its caret fits a field of one line (0x00625aa0): the width of its
// text (or its asterisks, from their start) from its first character shown
// to its caret is less than its jgl surface's less its padding each side.
bool civ3::ui::edit_field_caret_fits(TextField f) {
	civ3::storage_t<char[ef::mask_size]> buffer_storage{};
	const gaddr<char> buffer = civ3::local_view<char[ef::mask_size]>(buffer_storage).ptr();
	const civ3::Surface surface = f.form().surface();
	if (ef::masked(f)) ef::mask(f, buffer.as<char>());
	const int32_t room = ef::surface_width(surface);
	const gaddr<int8_t> from = ef::masked(f) ? buffer.as<int8_t>() : f.text().get() + f.first_shown().get();
	const int32_t width = static_cast<int32_t>(civ3::engine::surface_text_width_n(surface, from.as<const char>(), static_cast<uint32_t>(f.caret() - f.first_shown())));
	return width < room - 2 * f.padding();
}
// The offset of its text under (x, y) (0x00625bc0), the point kept inside
// its jgl surface, from the starts of its lines (or, given none, its own
// wrap's) and their count: in a field of one line, past its padding, the
// first character at least as wide as the point is, one less before the
// caret, or (left of the padding) one character less shown and the first;
// in one of several lines, the same along the line under the point (the
// line's start left of the padding), -1 for none.
int32_t civ3::ui::edit_field_hit(TextField f, int32_t input_x, int32_t input_y, gaddr<gaddr<const char>> lines, int32_t input_count_slot) {
	int32_t input_x_slot_storage = input_x;
	gaddr<const char> line_storage[ef::line_capacity]{};
	civ3::storage_t<char[ef::mask_size]> buffer_storage{};
	const gaddr<char> buffer = civ3::local_view<char[ef::mask_size]>(buffer_storage).ptr();
	const Local<int32_t> x_slot = civ3::local_view<int32_t>(input_x_slot_storage), count_slot = civ3::local_view<int32_t>(input_count_slot);
	const civ3::Surface surface = f.form().surface();
	// The point kept in the surface, the original keeping x in its slot.
	int32_t x = input_x > 0 ? input_x : 0;
	x_slot.set(x);
	if (x >= ef::surface_width(surface) - 1) {
		x = ef::surface_width(surface) - 1;
		x_slot.set(x);
	}
	int32_t y = input_y > 0 ? input_y : 0;
	if (y >= ef::surface_height(surface) - 1) y = ef::surface_height(surface) - 1;
	const auto lines_shown = [&] {
		const int32_t height = ef::surface_height(surface);
		return civ3::checked_div(height, ef::line_height(f), "edit_field_hit");
	};
	const auto along = [&](gaddr<int8_t> from) {
		const int32_t n = length_at(from);
		int32_t k = 0;
		while (k < n) {
			if (static_cast<int32_t>(civ3::engine::surface_text_width_n(surface, from.as<const char>(), static_cast<uint32_t>(k))) >= x) break;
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
		gaddr<int8_t> from = f.text().get() + static_cast<uint32_t>(f.first_shown());
		if (ef::masked(f)) {
			ef::mask(f, buffer.as<char>());
			from = buffer.as<int8_t>();
		}
		if (!Bytes(from).at<uint8_t>(0)) return 0;
		const int32_t k = along(from);
		return k < f.caret() ? f.first_shown() + k - 1 : f.first_shown() + k;
	}
	if (!lines) {
		lines = local_view<gaddr<const char>[ef::line_capacity]>(line_storage).ptr();
		edit_field_wrap(f, lines, count_slot.ptr());
	}
	const int32_t row = civ3::checked_div(y, ef::line_height(f), "edit_field_hit") +
	                    f.scroll_bar().position();
	if (row >= count_slot.get()) return -1;
	const gaddr<const char> start = elements(lines)[row].get();
	if (x < f.padding()) return start.as<int8_t>() - f.text().get();
	x -= f.padding();
	x_slot.set(x);
	return along(start.as<int8_t>()) + (start.as<int8_t>() - f.text().get());
}
// A character (slot 0x8c, 0x00624b50; `ch`, or 0 for a key without one,
// and its key): in a field of one line, Ctrl+C and Ctrl+X copy the
// selection to the clipboard (X then deletes it) and Ctrl+V pastes the
// clipboard's text over it, up to the field's limit; else the character,
// or a key of the numeric keypad's, replaces the selection or goes in at
// the caret, below 255 characters and the limit. 1 for a key it takes, 0
// for the control characters and the others.
int32_t civ3::ui::edit_field_character(TextField f, int32_t ch, uint32_t key) {
	const int32_t rows = ef::rows(f, "edit_field_character");
	const gaddr<int8_t> text = f.text().get();
	if (rows <= 1 && (key & control_flag)) {
		key &= ~control_flag;
		if (key == 'C' || key == 'X') {
			if (f.caret() == f.selection()) return 1;
			const int32_t first = std::min(f.caret().get(), f.selection().get());
			const int32_t last = std::max(f.caret().get(), f.selection().get());
			const Bytes bytes(text + static_cast<uint32_t>(first));
			const std::string_view selection(reinterpret_cast<const char*>(bytes.contiguous_data()),
				static_cast<size_t>(last - first));
			if (!platform::clipboard::set(selection) || key != 'X') return 1;
			const int32_t anchor = f.selection(), caret = f.caret();
			if (anchor < caret) {
				move_string(text + static_cast<uint32_t>(anchor), text + static_cast<uint32_t>(caret));
				f.caret() = f.selection();
			} else {
				move_string(text + static_cast<uint32_t>(caret), text + static_cast<uint32_t>(anchor));
				f.selection() = f.caret();
			}
			f.changed() = 1;
			redraw(f);
			return 1;
		}
		if (key == 'V') {
			const bool opened = platform::clipboard::read([&](std::string_view pasted) {
				// What follows the selection (or the caret), which the paste
				// goes before.
				std::string tail;
				const int32_t anchor = f.selection(), caret = f.caret();
				bool full = false;
				if (anchor != caret) {
					tail = Bytes(text + static_cast<uint32_t>(anchor > caret ? anchor : caret)).str();
					Bytes(text).at<uint8_t>(static_cast<uint32_t>(anchor < caret ? anchor : caret)) = 0;
				} else if (length_at(text) == static_cast<int32_t>(f.length().get())) {
					// The original beeps here too (MessageBeep).
					full = true;
				} else {
					tail = Bytes(text + static_cast<uint32_t>(caret)).str();
					Bytes(text).at<uint8_t>(static_cast<uint32_t>(caret)) = 0;
				}
				if (!full) {
					// The runtime's strncat of each, up to the limit.
					const auto append = [&](const char* from) {
						const int32_t room = static_cast<int32_t>(f.length().get()) - length_at(text);
						const gaddr<int8_t> end = text + static_cast<uint32_t>(length_at(text));
						const size_t n = std::min(std::strlen(from), static_cast<size_t>(static_cast<uint32_t>(room)));
						const Bytes output(end);
						output.copy(from, n);
						output.at<uint8_t>(static_cast<uint32_t>(n)) = 0;
					};
					append(std::string(pasted).c_str());
					append(tail.c_str());
					f.changed() = 1;
					f.caret() = length_at(text) - static_cast<int32_t>(tail.size());
					f.selection() = f.caret();
				}
			});
			if (!opened) return 1;
			if (f.changed()) redraw(f);
			return 1;
		}
	}
	if (ch == 0) {
		ch = keypad(key);
		if (ch < 0) return 0;
	} else if (ch >= 0 && ch < 0x20) {
		return 0;
	}
	if (length_at(text) == static_cast<int32_t>(f.length().get()) && f.selection() == f.caret()) return beep();
	const int32_t anchor = f.selection(), caret = f.caret();
	if (anchor != caret) {
		const int32_t from = anchor < caret ? anchor : caret, to = anchor < caret ? caret : anchor;
		Bytes(text).at<uint8_t>(static_cast<uint32_t>(from)) = static_cast<uint8_t>(ch);
		if (to - from > 1) move_string(text + static_cast<uint32_t>(from) + 1, text + static_cast<uint32_t>(to));
		f.caret() = from + 1;
		f.selection() = from + 1;
	} else {
		if (length_at(text) == 0xff) return beep();
		const gaddr<int8_t> at = text + static_cast<uint32_t>(caret);
		if (Bytes(at).at<uint8_t>(0)) move_string(at + 1, at);
		else Bytes(at).at<uint8_t>(1) = 0;
		Bytes(text).at<uint8_t>(static_cast<uint32_t>(f.caret())) = static_cast<uint8_t>(ch);
		f.caret() += 1;
		f.selection() += 1;
		if (rows <= 1) scroll_to_caret(f);
	}
	f.changed() = 1;
	redraw(f);
	return 1;
}
// A key (slot 0x90, 0x006250f0; its virtual key, 0x10000 with Shift and
// 0x20000 with Ctrl, which it keeps as its modifiers): Backspace and Delete
// (without modifiers), Home and End, and the arrows (Ctrl+Left and
// Ctrl+Right by words, Shift keeping the selection's start; Up and Down in
// a field of several lines). 1 for a key it takes, 0 for the others, Tab
// and the numeric keypad's among them.
int32_t civ3::ui::edit_field_key(TextField f, uint32_t key) {

	switch (key) {
	case 9: case 0x6a: case 0x6b: case 0x6d: case 0x6e: case 0x6f: return 0;
	default: break;
	}
	if (0x60 <= static_cast<int32_t>(key) && static_cast<int32_t>(key) <= 0x69) return 0;
	const int32_t rows = ef::rows(f, "edit_field_key");
	f.modifiers() = 0;
	if (key & shift_flag) f.modifiers() = TextField::shift;
	if (key & control_flag) f.modifiers() |= TextField::control;
	const bool shift = f.modifiers() & TextField::shift;
	const auto done = [&](bool changed) {
		if (changed) f.changed() = 1;
		redraw(f);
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
		if (f.modifiers()) return beep();
		if (f.selection() != f.caret()) {
			delete_selection(f, 1);
		} else {
			if (f.caret() == 0) return beep();
			const gaddr<int8_t> at = text + static_cast<uint32_t>(f.caret());
			if (Bytes(at).at<uint8_t>(0)) move_string(at - 1, at);
			else Bytes(at - 1).at<uint8_t>(0) = 0;
		}
		f.caret() -= 1;
		f.selection() = f.caret();
		keep_shown();
		return done(true);
	}
	case 0x23: { // End: a field of one line shows as much before it as fits
		const int32_t n = length_at(text);
		f.caret() = n;
		if (!shift) f.selection() = n;
		gaddr<int8_t> from = text + static_cast<uint32_t>(n);
		while (from > f.text().get()) {
			const int32_t room = ef::surface_width(ef::surface(f));
			const int32_t width = static_cast<int32_t>(civ3::engine::surface_text_width(ef::surface(f), from.as<const char>()));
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
			const gaddr<int8_t> at = text + static_cast<uint32_t>(caret);
			if (Bytes(at - 1).at<uint8_t>(0) != ' ') {
				gaddr<int8_t> back = at - 1;
				while (back > text && Bytes(back).at<uint8_t>(0) != ' ') back -= 1;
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
		if ((f.modifiers() & TextField::control) && Bytes(text).at<uint8_t>(static_cast<uint32_t>(f.caret())) != ' ') {
			const auto suffix = Bytes(text + static_cast<uint32_t>(f.caret())).str();
			const size_t space = suffix.find(' ');
			step = static_cast<int32_t>(space == std::string_view::npos ? suffix.size() : space + 1);
		}
		f.caret() += step;
		if (f.caret() > static_cast<int32_t>(f.length().get())) f.caret() = static_cast<int32_t>(f.length().get());
		const gaddr<int8_t> before = f.text().get() + static_cast<uint32_t>(f.caret()) - 1;
		if (!Bytes(before).at<uint8_t>(0)) {
			if (length_at(f.text().get()) == static_cast<int32_t>(f.length().get())) return beep();
			Bytes(before).at<uint8_t>(0) = ' ';
			Bytes(f.text()).at<uint8_t>(static_cast<uint32_t>(f.caret())) = 0;
		}
		if (rows <= 1) scroll_to_caret(f);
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
		edit_field_wrap(f, lines, count.ptr());
		edit_field_caret_point(f, lines, count.get(), f.caret().get(), x_at.ptr(), y_at.ptr());
		const int32_t line_height = ef::line_height(f);
		const int32_t y = y_at.get() + ((key & 0xffff) == 0x26 ? -line_height : line_height);
		if (y < 0) return 1;
		const int32_t at = civ3::ui::edit_field_hit(f, x_at.get(), y, lines, count.get());
		if (at < 0) return 1;
		f.caret() = at;
		follow();
		return done(true);
	}
	case 0x2e: { // Delete
		if (f.modifiers()) return beep();
		if (f.selection() != f.caret()) {
			delete_selection(f, 0);
		} else {
			const gaddr<int8_t> at = text + static_cast<uint32_t>(f.caret());
			if (!Bytes(at).at<uint8_t>(0)) return beep();
			move_string(at, at + 1);
		}
		f.selection() = f.caret();
		keep_shown();
		return done(false);
	}
	default: return 0;
	}
}
namespace {

using civ3::engine::window_system;

// The caret to the offset under (x, y), where there is one: the hit test
// called from `depth` below the entry esp, the registers the original
// saved first (its line starts in a masked field point into its wrap's
// local, which the caret then holds an offset to).
void caret_to(TextField f, int32_t x, int32_t y) {
	const int32_t old = f.caret();
	f.caret() = civ3::ui::edit_field_hit(f, x, y, civ3::gaddr<civ3::gaddr<const char>>(nullptr), 1);
	if (f.caret() < 0) f.caret() = old;
}

} // namespace

// The mouse's press (slot 0x78, 0x00625900; at x, y): the field holds the
// input where nothing does, and the caret goes to the point, the selection
// with it but with Shift held.
void civ3::ui::edit_field_press(TextField f, int32_t x, int32_t y) {
	if (!window_system().input_holder().get()) {
		window_system().input_holder().set(f.form().window());
		window_system().secondary_input_holder() = nullptr;
	}
	caret_to(f, x, y);
	if (!platform::input::is_key_down(platform::input::Key::shift)) f.selection() = f.caret();
	redraw(f);
}
// Its release (slot 0x7c, 0x00625970): the input let go where the field
// holds it (told with its slot 0x10), and the caret to the point.
void civ3::ui::edit_field_release(TextField f, int32_t x, int32_t y) {
	if (civ3::same_place(window_system().input_holder().get(), f)) {
		window_system().input_holder() = nullptr;
		f.form().window().released();
	}
	if (civ3::same_place(window_system().secondary_input_holder().get(), f)) window_system().secondary_input_holder() = nullptr;
	caret_to(f, x, y);
	redraw(f);
}
// The mouse's move while the field holds it (slot 0x6c, 0x006259e0): the
// caret to the point, and above or below the field its scroll bar (where
// shown) a line on.
void civ3::ui::edit_field_mouse_move(TextField f, int32_t x, int32_t y) {
	const gaddr<civ3::Window> input = window_system().input_holder().get(), input2 = window_system().secondary_input_holder().get();
	if (!civ3::same_place(input, f) && (!civ3::same_place(input2, f) || !input || !input2)) return;
	caret_to(f, x, y);
	const civ3::ScrollBar scroll = f.scroll_bar();
	if (civ3::engine::window_shown(scroll.as<civ3::Window>())) {
		const int32_t first = scroll.position();
		if (y < 0 && first != 0) {
			civ3::ui::scroll_bar_set_position(scroll, first - 1);
		} else if (y > ef::surface_height(ef::surface(f))) {
			civ3::ui::scroll_bar_set_position(scroll, scroll.position() + 1);
		}
	}
	redraw(f);
}
