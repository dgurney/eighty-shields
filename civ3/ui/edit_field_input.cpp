// The edit field's input: its characters, with the clipboard's copy, cut and
// paste; its keys, which move the caret and delete; the mouse's press,
// release and moves; and the two helpers they share, whether the caret fits
// a field of one line and the offset under a point. The clipboard and the
// keyboard's state are the imports the original calls, which the platform
// layer answers (hle/src/user32.cpp).
#include "civ3/override.h"
#include "civ3/ui/edit_field.h"
#include "civ3/ui/scroll_bar.h"

#include <algorithm>
#include <cstring>
#include <string>

CIV3_HAND_WRITTEN(surface_text_width);
CIV3_HAND_WRITTEN(surface_text_width_n);
CIV3_HAND_WRITTEN(window_shown);
CIV3_HAND_WRITTEN(edit_field_wrap);
CIV3_HAND_WRITTEN(edit_field_caret_point);
CIV3_HAND_WRITTEN(edit_field_caret_fits);
CIV3_HAND_WRITTEN(edit_field_hit);

namespace {

using civ3::TextField;
namespace ef = civ3::edit_field;

uint32_t u(int32_t v) { return static_cast<uint32_t>(v); }
int32_t s32(uint32_t v) { return static_cast<int32_t>(v); }

int32_t length_at(rc::Cpu& c, uint32_t text) { return static_cast<int32_t>(std::strlen(civ3::ptr(c, text))); }
// The C runtime's memmove of `from`'s string and its NUL to `to`.
void move_string(rc::Cpu& c, uint32_t to, uint32_t from) {
	civ3::guest_copy(c.mem, to, c.mem + from, static_cast<size_t>(length_at(c, from)) + 1);
}

void redraw(rc::Cpu& c, TextField f) { civ3::call_virtual(c, f.addr, TextField::redraw); }
int32_t beep(rc::Cpu& c) {
	civ3::call_import(c, civ3::imports::MessageBeep, {0});
	return 1;
}

// The selection deleted, the text from its end moved to its start; the
// caret where the selection started, or (`keep_caret`) where it was.
void delete_selection(rc::Cpu& c, TextField f, int32_t lead) {
	const uint32_t text = f.text().get();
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
	while (!civ3::call_method(c, civ3_edit_field_caret_fits, f.addr)) f.first_shown() += 1;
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

// The clipboard's format of text (CF_TEXT) and its blocks' flags
// (GMEM_DDESHARE).
constexpr uint32_t cf_text = 1, gmem_ddeshare = 0x2000;
// The keys' flags in the key's word above its virtual key.
constexpr uint32_t shift_flag = 0x10000, control_flag = 0x20000;

} // namespace

// Whether its caret fits a field of one line (0x00625aa0): the width of its
// text (or its asterisks, from their start) from its first character shown
// to its caret is less than its jgl surface's less its padding each side.
CIV3_THISCALL(edit_field_caret_fits, 0) {
	const TextField f(c, c.ecx);
	constexpr uint32_t depth = 0x110;
	const uint32_t buffer = c.esp - 0x100, surface = ef::surface(f);
	if (ef::masked(f)) ef::mask(c, f, buffer);
	const int32_t room = ef::jgl_size(c, surface, ef::jgl_width, depth);
	const uint32_t from = ef::masked(f) ? buffer : f.text().get() + u(f.first_shown());
	const int32_t width = s32(civ3::method_at(c, depth, civ3_surface_text_width_n, surface,
	                                          {from, u(f.caret() - f.first_shown())}));
	return width < room - 2 * f.padding();
}

// The offset of its text under (x, y) (0x00625bc0), the point kept inside
// its jgl surface, from the starts of its lines (or, given none, its own
// wrap's) and their count: in a field of one line, past its padding, the
// first character at least as wide as the point is, one less before the
// caret, or (left of the padding) one character less shown and the first;
// in one of several lines, the same along the line under the point (the
// line's start left of the padding), -1 for none.
CIV3_THISCALL(edit_field_hit, 4) {
	const TextField f(c, c.ecx);
	constexpr uint32_t depth = 0x1114;
	const uint32_t buffer = c.esp - 0x1100, own_lines = c.esp - 0x1000;
	const uint32_t x_slot = c.esp + 4, count_slot = c.esp + 0x10;
	const uint32_t surface = ef::surface(f);
	// The point kept in the surface, the original keeping x in its slot.
	int32_t x = s32(A(0)) > 0 ? s32(A(0)) : 0;
	rc::wr32(c.mem, x_slot, u(x));
	if (x >= ef::jgl_size(c, surface, ef::jgl_width, depth) - 1) {
		x = ef::jgl_size(c, surface, ef::jgl_width, depth) - 1;
		rc::wr32(c.mem, x_slot, u(x));
	}
	int32_t y = s32(A(1)) > 0 ? s32(A(1)) : 0;
	if (y >= ef::jgl_size(c, surface, ef::jgl_height, depth) - 1) y = ef::jgl_size(c, surface, ef::jgl_height, depth) - 1;
	const auto lines_shown = [&] {
		const int32_t height = ef::jgl_size(c, surface, ef::jgl_height, depth);
		return ef::divide(c, height, ef::line_height(c, f, depth), "edit_field_hit");
	};
	const auto along = [&](uint32_t from) {
		const int32_t n = length_at(c, from);
		int32_t k = 0;
		while (k < n) {
			if (s32(civ3::method_at(c, depth, civ3_surface_text_width_n, surface, {from, u(k)})) >= x) break;
			++k;
		}
		return k;
	};
	if (lines_shown() < 1 || lines_shown() <= 1) {
		if (x < f.padding()) {
			if (f.first_shown() != 0) f.first_shown() -= 1;
			return u(f.first_shown());
		}
		x -= f.padding();
		rc::wr32(c.mem, x_slot, u(x));
		uint32_t from = f.text().get() + u(f.first_shown());
		if (ef::masked(f)) {
			ef::mask(c, f, buffer);
			from = buffer;
		}
		if (!rc::rd8(c.mem, from)) return 0;
		const int32_t k = along(from);
		return u(k < f.caret() ? f.first_shown() + k - 1 : f.first_shown() + k);
	}
	uint32_t lines = A(2);
	if (!lines) {
		lines = own_lines;
		civ3::method_at(c, depth, civ3_edit_field_wrap, f.addr, {lines, count_slot});
	}
	const int32_t row = ef::divide(c, y, ef::line_height(c, f, depth), "edit_field_hit") +
	                    s32(rc::rd32(c.mem, f.addr + ef::first_line));
	if (row >= s32(rc::rd32(c.mem, count_slot))) return u(-1);
	const uint32_t start = rc::rd32(c.mem, lines + 4 * u(row));
	if (x < f.padding()) return start - f.text().get();
	x -= f.padding();
	rc::wr32(c.mem, x_slot, u(x));
	return u(along(start)) - f.text().get() + start;
}

// A character (slot 0x8c, 0x00624b50; `ch`, or 0 for a key without one,
// and its key): in a field of one line, Ctrl+C and Ctrl+X copy the
// selection to the clipboard (X then deletes it) and Ctrl+V pastes the
// clipboard's text over it, up to the field's limit; else the character,
// or a key of the numeric keypad's, replaces the selection or goes in at
// the caret, below 255 characters and the limit. 1 for a key it takes, 0
// for the control characters and the others.
CIV3_THISCALL(edit_field_character, 2) {
	const TextField f(c, c.ecx);
	constexpr uint32_t depth = 0x118;
	const int32_t rows = ef::rows(c, f, depth, "edit_field_character");
	const uint32_t text = f.text().get();
	uint32_t key = A(1);
	if (rows <= 1 && (key & control_flag)) {
		key &= ~control_flag;
		const auto import = [&](uint32_t slot, std::initializer_list<uint32_t> args = {}) {
			return civ3::import_at(c, depth, slot, args);
		};
		if (key == 'C' || key == 'X') {
			if (f.caret() == f.selection()) return 1;
			if (!import(civ3::imports::OpenClipboard, {0})) return 1;
			import(civ3::imports::EmptyClipboard);
			const int32_t span = f.caret() > f.selection() ? f.caret() - f.selection() : f.selection() - f.caret();
			const uint32_t block = import(civ3::imports::GlobalAlloc, {gmem_ddeshare, u(span + 1)});
			uint32_t set = block;
			if (block) {
				const uint32_t to = import(civ3::imports::GlobalLock, {block});
				if (!to) {
					set = 0;
				} else {
					// The runtime's strncpy of the selection (0x00624c89), then
					// its NUL, which the original leaves as GlobalAlloc gave it
					// and the clipboard takes as a character where it is not 0
					// (docs/re/departures.md, "The clipboard's copy past its
					// selection").
					const int32_t from = f.caret() < f.selection() ? f.caret() : f.selection();
					const uint32_t source = f.text().get() + u(from);
					bool ended = false;
					for (int32_t k = 0; k < span; ++k) {
						const uint8_t ch = ended ? 0 : rc::rd8(c.mem, source + u(k));
						if (!ch) ended = true;
						rc::wr8(c.mem, to + u(k), ch);
					}
					rc::wr8(c.mem, to + u(span), 0);
					import(civ3::imports::GlobalUnlock, {block});
					set = import(civ3::imports::SetClipboardData, {cf_text, block});
				}
			}
			import(civ3::imports::CloseClipboard);
			if (!set || key != 'X') return 1;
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
			if (!import(civ3::imports::OpenClipboard, {0})) return 1;
			const uint32_t block = import(civ3::imports::GetClipboardData, {cf_text});
			const uint32_t pasted = block ? import(civ3::imports::GlobalLock, {block}) : 0;
			if (pasted) {
				// What follows the selection (or the caret), which the paste
				// goes before.
				std::string tail;
				const int32_t anchor = f.selection(), caret = f.caret();
				bool full = false;
				if (anchor != caret) {
					tail = civ3::ptr(c, text + u(anchor > caret ? anchor : caret));
					rc::wr8(c.mem, text + u(anchor < caret ? anchor : caret), 0);
				} else if (length_at(c, text) == s32(f.length())) {
					full = true;
					civ3::import_at(c, depth, civ3::imports::MessageBeep, {0});
				} else {
					tail = civ3::ptr(c, text + u(caret));
					rc::wr8(c.mem, text + u(caret), 0);
				}
				if (!full) {
					// The runtime's strncat of each, up to the limit.
					const auto append = [&](const char* from) {
						const int32_t room = s32(f.length()) - length_at(c, text);
						const uint32_t end = text + u(length_at(c, text));
						const size_t n = std::min(std::strlen(from), static_cast<size_t>(static_cast<uint32_t>(room)));
						civ3::guest_copy(c.mem, end, from, n);
						rc::wr8(c.mem, end + static_cast<uint32_t>(n), 0);
					};
					append(std::string(civ3::ptr(c, pasted)).c_str());
					append(tail.c_str());
					f.changed() = 1;
					f.caret() = length_at(c, text) - static_cast<int32_t>(tail.size());
					f.selection() = f.caret();
				}
				import(civ3::imports::GlobalUnlock, {block});
			}
			import(civ3::imports::CloseClipboard);
			if (f.changed()) redraw(c, f);
			return 1;
		}
	}
	int32_t ch = s32(A(0));
	if (ch == 0) {
		ch = keypad(key);
		if (ch < 0) return 0;
	} else if (ch >= 0 && ch < 0x20) {
		return 0;
	}
	if (length_at(c, text) == s32(f.length()) && f.selection() == f.caret()) return beep(c);
	const int32_t anchor = f.selection(), caret = f.caret();
	if (anchor != caret) {
		const int32_t from = anchor < caret ? anchor : caret, to = anchor < caret ? caret : anchor;
		rc::wr8(c.mem, text + u(from), static_cast<uint8_t>(ch));
		if (to - from > 1) move_string(c, text + u(from) + 1, text + u(to));
		f.caret() = from + 1;
		f.selection() = from + 1;
	} else {
		if (length_at(c, text) == 0xff) return beep(c);
		const uint32_t at = text + u(caret);
		if (rc::rd8(c.mem, at)) move_string(c, at + 1, at);
		else rc::wr8(c.mem, at + 1, 0);
		rc::wr8(c.mem, text + u(f.caret()), static_cast<uint8_t>(ch));
		f.caret() += 1;
		f.selection() += 1;
		if (rows <= 1) scroll_to_caret(c, f);
	}
	f.changed() = 1;
	redraw(c, f);
	return 1;
}

// A key (slot 0x90, 0x006250f0; its virtual key, 0x10000 with Shift and
// 0x20000 with Ctrl, which it keeps as its modifiers): Backspace and Delete
// (without modifiers), Home and End, and the arrows (Ctrl+Left and
// Ctrl+Right by words, Shift keeping the selection's start; Up and Down in
// a field of several lines). 1 for a key it takes, 0 for the others, Tab
// and the numeric keypad's among them.
CIV3_THISCALL(edit_field_key, 1) {
	const TextField f(c, c.ecx);
	constexpr uint32_t depth = 0x101c;
	const uint32_t key = A(0);
	const uint32_t y_at = c.esp - 0x100c, count_at = c.esp - 0x1008, x_at = c.esp - 0x1004, lines = c.esp - 0x1000;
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
	const uint32_t text = f.text().get();
	switch (key & 0xffff) {
	case 8: { // Backspace
		if (f.modifiers()) return beep(c);
		if (f.selection() != f.caret()) {
			delete_selection(c, f, 1);
		} else {
			if (f.caret() == 0) return beep(c);
			const uint32_t at = text + u(f.caret());
			if (rc::rd8(c.mem, at)) move_string(c, at - 1, at);
			else rc::wr8(c.mem, at - 1, 0);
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
		uint32_t from = text + u(n);
		while (from > f.text().get()) {
			const int32_t room = ef::jgl_size(c, ef::surface(f), ef::jgl_width, depth);
			const int32_t width = s32(civ3::method_at(c, depth, civ3_surface_text_width, ef::surface(f), {from}));
			if (width >= room - 2 * f.padding()) break;
			--from;
		}
		if (from != f.text().get()) ++from;
		f.first_shown() = rows <= 1 ? s32(from - f.text().get()) : s32(rc::rd32(c.mem, f.addr + ef::last_first_line));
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
			const uint32_t at = text + u(caret);
			if (rc::rd8(c.mem, at - 1) != ' ') {
				uint32_t back = at - 1;
				while (back > text && rc::rd8(c.mem, back) != ' ') --back;
				step = back ? s32(at - back) : caret;
			}
		}
		f.caret() = caret - step;
		keep_shown();
		follow();
		return done(true);
	}
	case 0x27: { // Right, by a word with Ctrl; past the end it adds a space
		int32_t step = 1;
		if ((f.modifiers() & TextField::control) && rc::rd8(c.mem, text + u(f.caret())) != ' ') {
			const char* at = civ3::ptr(c, text + u(f.caret()));
			if (const char* space = std::strchr(at, ' ')) step = s32(static_cast<uint32_t>(space - civ3::ptr(c, text))) - f.caret() + 1;
			else step = static_cast<int32_t>(std::strlen(at));
		}
		f.caret() += step;
		if (f.caret() > s32(f.length())) f.caret() = s32(f.length());
		const uint32_t before = f.text().get() + u(f.caret()) - 1;
		if (!rc::rd8(c.mem, before)) {
			if (length_at(c, f.text().get()) == s32(f.length())) return beep(c);
			rc::wr8(c.mem, before, ' ');
			rc::wr8(c.mem, f.text().get() + u(f.caret()), 0);
		}
		if (rows <= 1) scroll_to_caret(c, f);
		follow();
		return done(true);
	}
	case 0x26: case 0x28: { // Up and Down: the offset a line above or below
		if (rows <= 1) return 0;
		civ3::method_at(c, depth, civ3_edit_field_wrap, f.addr, {lines, count_at});
		civ3::method_at(c, depth, civ3_edit_field_caret_point, f.addr,
		                {lines, rc::rd32(c.mem, count_at), u(f.caret()), x_at, y_at});
		const int32_t line_height = ef::line_height(c, f, depth);
		const int32_t y = s32(rc::rd32(c.mem, y_at)) + ((key & 0xffff) == 0x26 ? -line_height : line_height);
		if (y < 0) return 1;
		const int32_t at = s32(civ3::method_at(c, depth, civ3_edit_field_hit, f.addr,
		                                       {rc::rd32(c.mem, x_at), u(y), lines, rc::rd32(c.mem, count_at)}));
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
			const uint32_t at = text + u(f.caret());
			if (!rc::rd8(c.mem, at)) return beep(c);
			move_string(c, at, at + 1);
		}
		f.selection() = f.caret();
		keep_shown();
		return done(false);
	}
	default: return 0;
	}
}

namespace {

uint32_t state(rc::Cpu& c, uint32_t at) { return rc::rd32(c.mem, civ3::globals::ui_defaults + at); }
void set_state(rc::Cpu& c, uint32_t at, uint32_t v) { rc::wr32(c.mem, civ3::globals::ui_defaults + at, v); }

// The caret to the offset under (x, y), where there is one: the hit test
// called from `depth` below the entry esp, the registers the original
// saved first (its line starts in a masked field point into its wrap's
// local, which the caret then holds an offset to).
void caret_to(rc::Cpu& c, TextField f, uint32_t x, uint32_t y, uint32_t depth) {
	const int32_t old = f.caret();
	f.caret() = s32(civ3::method_at(c, depth, civ3_edit_field_hit, f.addr, {x, y, 0, 1}));
	if (f.caret() < 0) f.caret() = old;
}

namespace ws = civ3::ui::window_state;

} // namespace

// The mouse's press (slot 0x78, 0x00625900; at x, y): the field holds the
// input where nothing does, and the caret goes to the point, the selection
// with it but with Shift held.
CIV3_THISCALL(edit_field_press, 2) {
	const TextField f(c, c.ecx);
	if (!state(c, ws::input)) {
		set_state(c, ws::input, f.addr);
		set_state(c, ws::input2, 0);
	}
	caret_to(c, f, A(0), A(1), 8);
	if (!(civ3::call_import(c, civ3::imports::GetAsyncKeyState, {0x10}) & 0x8000)) f.selection() = f.caret();
	redraw(c, f);
	return c.eax;
}

// Its release (slot 0x7c, 0x00625970): the input let go where the field
// holds it (told with its slot 0x10), and the caret to the point.
CIV3_THISCALL(edit_field_release, 2) {
	const TextField f(c, c.ecx);
	if (state(c, ws::input) == f.addr) {
		set_state(c, ws::input, 0);
		civ3::call_virtual(c, f.addr, 0x10);
	}
	if (state(c, ws::input2) == f.addr) set_state(c, ws::input2, 0);
	caret_to(c, f, A(0), A(1), 8);
	redraw(c, f);
	return c.eax;
}

// The mouse's move while the field holds it (slot 0x6c, 0x006259e0): the
// caret to the point, and above or below the field its scroll bar (where
// shown) a line on.
CIV3_THISCALL(edit_field_mouse_move, 2) {
	const TextField f(c, c.ecx);
	const uint32_t input = state(c, ws::input), input2 = state(c, ws::input2);
	if (input != f.addr && (input2 != f.addr || !input || !input2)) return input;
	const int32_t y = s32(A(1));
	caret_to(c, f, A(0), A(1), 0xc);
	const civ3::ScrollBar scroll(c, f.addr + TextField::scroll_at);
	if (civ3::call_method(c, civ3_window_shown, scroll.addr)) {
		const int32_t first = s32(rc::rd32(c.mem, f.addr + ef::first_line));
		if (y < 0 && first != 0) {
			civ3::direct<civ3::ui::scroll_bar_set_position>(c, scroll, first - 1);
		} else if (y > ef::jgl_size(c, ef::surface(f), ef::jgl_height, 0)) {
			civ3::direct<civ3::ui::scroll_bar_set_position>(c, scroll, s32(rc::rd32(c.mem, f.addr + ef::first_line)) + 1);
		}
	}
	redraw(c, f);
	return c.eax;
}
