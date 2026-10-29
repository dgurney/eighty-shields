// The context menu (civ3/include/civ3/ui/context_menu.h, docs/re/interface.md,
// "The context menu"): its items, its separators, and its opening, which
// lays it out, places it and runs it. The same code in both releases but
// for the compilers': Steam's is compiled without optimisation, with getters
// of the form's and the screen's sizes, the font's line height, the window's
// parent, its capture and release, and the item's id that GOG's inlines, as
// it inlines the engine's string copies and heap.

#include "civ3/crt/runtime.h"
#include "civ3/override.h"
#include "civ3/ui/context_menu.h"

#include <cstring>

CIV3_RECOMPILED(context_menu_find);
CIV3_RECOMPILED(context_menu_measure);
CIV3_RECOMPILED(context_menu_check);
CIV3_RECOMPILED(context_menu_set_state);
CIV3_RECOMPILED(window_resize);
CIV3_RECOMPILED(window_move);
CIV3_HAND_WRITTEN(window_close);
CIV3_RECOMPILED(menu_bar_choose);
CIV3_RECOMPILED(menu_bar_close);

namespace civ3::ui {

namespace {

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
uint32_t rd32(const rc::Cpu& c, uint32_t a) { return rc::rd32(c.mem, a); }
void wr32(rc::Cpu& c, uint32_t a, uint32_t v) { rc::wr32(c.mem, a, v); }

// A copy of the guest string `s` in a new block of the heap, or 0 if the
// heap has none.
uint32_t copy_string(rc::Cpu& c, uint32_t s) {
	const uint32_t block = direct<crt::malloc>(c, static_cast<uint32_t>(std::strlen(ptr(c, s))) + 1).addr;
	if (block) copy_str(c, block, s);
	return block;
}

// The guest's strchr: the first `ch` in the string at `s`, or 0.
uint32_t find_char(const rc::Cpu& c, uint32_t s, char ch) {
	const char* p = std::strchr(ptr(c, s), ch);
	return p ? addr(c, p) : 0;
}

// The window that holds the input, and the one beside it [guess: the
// mouse's], in the interface's defaults.
const uint32_t input_capture = globals::ui_defaults + window_state::input;

// The line height of a font (Steam 0x00613590): its ascent and descent
// [guess], or its height where the first is negative.
int32_t line_height(const rc::Cpu& c, uint32_t font) {
	const auto at = [&](uint32_t o) { return static_cast<int32_t>(rd32(c, font + o)); };
	return at(8) >= 0 ? at(0x10) + at(8) : at(0xc);
}

} // namespace

int32_t context_menu_add_item(rc::Cpu& c, ContextMenu self, int32_t id, gaddr<int8_t> text, bool checked,
                              int32_t state) {
	if (self.count() >= ContextMenu::capacity) return ContextMenu::full;
	if (!text.addr || id == -1) return ContextMenu::bad_argument;
	if (static_cast<int32_t>(call_method(c, civ3_context_menu_find, self.addr, {u32(id)})) != -1)
		return ContextMenu::full;
	const MenuItem item = self.items()[u32(self.count())];
	item.id() = id;
	item.unknown_18() = 0;
	if (item.text()) return ContextMenu::slot_taken;
	// The text up to the '|', which the caller's string is cut at meanwhile.
	const uint32_t bar = find_char(c, text.addr, '|');
	if (bar) rc::wr8(c.mem, bar, 0);
	const uint32_t copy = direct<crt::malloc>(c, static_cast<uint32_t>(std::strlen(ptr(c, text.addr))) + 1).addr;
	item.text().set(copy);
	if (!copy) {
		item.id() = -1;
		return ContextMenu::out_of_memory;
	}
	rc::wr8(c.mem, copy, 0);
	item.key() = nullptr;
	// Without its '&', unless it is followed by a space; a second '&' stands
	// for itself, and any other letter is the key.
	const uint32_t amp = find_char(c, text.addr, '&');
	if (!amp || rc::rd8(c.mem, amp + 1) == ' ') {
		copy_str(c, copy, text.addr);
	} else {
		rc::wr8(c.mem, amp, 0);
		copy_str(c, copy, text.addr);
		rc::wr8(c.mem, amp, '&');
		if (rc::rd8(c.mem, amp + 1) != '&')
			item.key().set(copy + static_cast<uint32_t>(std::strlen(ptr(c, copy))));
		copy_str(c, copy + static_cast<uint32_t>(std::strlen(ptr(c, copy))), amp + 1);
	}
	if (bar) {
		const uint32_t after = copy_string(c, bar + 1);
		item.after_bar().set(after);
		if (!after) {
			item.id() = -1;
			return ContextMenu::out_of_memory;
		}
		rc::wr8(c.mem, bar, '|');
	}
	item.flags() = MenuItem::used;
	self.dirty() = 1;
	call_method(c, civ3_context_menu_measure, self.addr, {text.addr});
	++self.rows();
	++self.count();
	int32_t result = ContextMenu::ok;
	if (checked) result = static_cast<int32_t>(call_method(c, civ3_context_menu_check, self.addr, {u32(id)}));
	if (result == ContextMenu::ok && state)
		result = static_cast<int32_t>(call_method(c, civ3_context_menu_set_state, self.addr, {u32(id), u32(state)}));
	return result;
}

int32_t context_menu_add_separator(rc::Cpu&, ContextMenu self, int32_t id) {
	++self.count();
	if (self.count() > ContextMenu::capacity) {
		--self.count();
		return ContextMenu::full;
	}
	if (id == -1) return ContextMenu::bad_argument;
	bool free = false;
	for (uint32_t k = 0; k < ContextMenu::capacity; ++k)
		if (self.items()[k].id() == -1) {
			free = true;
			break;
		}
	if (!free) return ContextMenu::full;
	const MenuItem item = self.items()[u32(self.count() - 1)];
	if (item.text()) return ContextMenu::slot_taken;
	item.id() = id;
	item.flags() = MenuItem::used;
	item.flags() |= MenuItem::separator;
	self.dirty() = 1;
	++self.rows();
	return ContextMenu::ok;
}

int32_t context_menu_open(rc::Cpu& c, ContextMenu self, int32_t x, int32_t y, int32_t flag) {
	const Form form = self.form();
	self.run_flag() = flag;
	if (self.dirty()) {
		const int32_t margin = static_cast<int32_t>(rd32(c, globals::menu_margin));
		const int32_t border = static_cast<int32_t>(rd32(c, globals::menu_border));
		int32_t width = self.text_width() + 2 * margin + 2 * border;
		const uint32_t font = rd32(c, globals::font_14);
		const int32_t row = line_height(c, font) > self.row_height() ? line_height(c, font) : self.row_height();
		const int32_t height = self.rows() * row + 2 * border;
		if (width != form_width(c, form) || height != form_height(c, form)) {
			if (width > 1 && (width & 1)) --width;
			call_method(c, civ3_window_resize, self.addr, {u32(width), u32(height), 0, 0});
		}
		self.dirty() = 0;
	}
	self.chosen() = -1;
	if (self.style() & ContextMenu::from_right) x -= form_width(c, form);
	// The getters are called in the original's order, the form's first.
	const auto too_wide = [&] {
		const int32_t w = form_width(c, form);
		return screen_width(c) < x + w;
	};
	const auto too_high = [&] {
		const int32_t h = form_height(c, form);
		return screen_height(c) < y + h;
	};
	if (!form.window().parent()) {
		// On the screen: next to the click, on its other side where it
		// would go off the screen.
		++x;
		++y;
		if (too_wide()) x -= form_width(c, form);
		if (too_high()) y -= form_height(c, form);
		if (x < 0) x = 0;
		if (y < 0) y = 0;
	} else {
		if (x < 0) x = 0;
		if (y < 0) y = 0;
		if (too_wide()) {
			const int32_t screen = screen_width(c);
			x = screen - form_width(c, form);
		}
		if (too_high()) {
			const int32_t screen = screen_height(c);
			y = screen - form_height(c, form);
		}
	}
	wr32(c, globals::menu_hover, 0);
	wr32(c, globals::menu_hover + 4, 0);
	call_method(c, civ3_window_move, self.addr, {u32(x), u32(y)});
	const bool own = !form.window().parent();
	// A menu of its own takes the input while no other window has.
	if (own && !rd32(c, input_capture)) {
		wr32(c, input_capture, self.addr);
		wr32(c, input_capture + 4, 0);
	}
	wr32(c, globals::menu_open, self.addr);
	call_virtual(c, self.addr, Window::run, {1, u32(flag), 0});
	wr32(c, globals::menu_open, 0);
	if (own) {
		if (rd32(c, input_capture) == self.addr) {
			wr32(c, input_capture, 0);
			call_virtual(c, self.addr, Window::released);
		}
		if (rd32(c, input_capture + 4) == self.addr) wr32(c, input_capture + 4, 0);
	}
	call_method(c, civ3_window_close, self.addr);
	const int32_t chosen = self.chosen();
	if (chosen != -1 && self.owner()) {
		if (!(self.items()[u32(chosen)].flags() & MenuItem::submenu)) {
			const int32_t id = chosen < ContextMenu::capacity && chosen >= 0 ? self.items()[u32(chosen)].id().get() : -1;
			call_method(c, civ3_menu_bar_choose, self.owner().get(), {u32(id)});
		} else {
			call_method(c, civ3_menu_bar_close, self.owner().get());
		}
	}
	return self.chosen();
}

} // namespace civ3::ui

CIV3_ADAPTER(context_menu_add_item, civ3::ui::context_menu_add_item);
CIV3_ADAPTER(context_menu_add_separator, civ3::ui::context_menu_add_separator);
CIV3_ADAPTER(context_menu_open, civ3::ui::context_menu_open);
