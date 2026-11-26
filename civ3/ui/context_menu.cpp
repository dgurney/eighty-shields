#include "civ3/engine/window_state.h"
// The context menu (civ3/include/civ3/ui/context_menu.h): its items, its
// separators, and its opening, which lays it out, places it and runs it. The
// original inlines the getters of the form's and the screen's sizes, the
// font's line height, the window's parent, its capture and release, and the
// item's id, and the engine's string copies and heap.

#include "civ3/crt/runtime.h"
#include "civ3/engine/native/window_layout.h"
#include "civ3/engine/native/window_manager.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/native/menu_bar.h"
#include "civ3/guest/bytes.h"
#include "civ3/guest/override.h"
#include "civ3/ui/context_menu.h"



namespace civ3::ui {

namespace {

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
CIV3_GLOBAL(menu_hover, menu_hover, uint32_t[2]);
CIV3_GLOBAL(open_context_menu, menu_open, gaddr<ContextMenu>);

// A copy of the guest string `s` in a new block of the heap, or 0 if the
// heap has none.
gaddr<void> copy_string(rc::Cpu& c, Bytes source) {
	const gaddr<void> block = direct<crt::malloc>(c, static_cast<uint32_t>(source.str().size()) + 1);
	if (block) Bytes(c, block).strcpy(source);
	return block;
}

Bytes find_char(const rc::Cpu& c, Bytes text, char ch) {
	const size_t offset = text.str().find(ch);
	return offset == std::string_view::npos ? Bytes(c, gaddr<char>(nullptr)) : text + static_cast<uint32_t>(offset);
}

int32_t line_height(DrawingFont font) {
	return font.extra_height() >= 0 ? font.baseline_height() + font.extra_height() : font.line_height().get();
}

} // namespace

int32_t context_menu_add_item(rc::Cpu& c, ContextMenu self, int32_t id, gaddr<int8_t> text, bool checked,
                              Sprite icon) {
	if (self.count() >= ContextMenu::capacity) return ContextMenu::full;
	if (!text || id == -1) return ContextMenu::bad_argument;
	if (civ3::direct<civ3::ui::context_menu_find>(c, self, id) != -1)
		return ContextMenu::full;
	const MenuItem item = self.items()[u32(self.count())];
	item.id() = id;
	item.marked() = 0;
	if (item.text()) return ContextMenu::slot_taken;
	// The text up to the '|', which the caller's string is cut at meanwhile.
	const Bytes source(c, text);
	const Bytes bar = find_char(c, source, '|');
	if (bar) bar.at<uint8_t>(0) = 0;
	const gaddr<void> copy = direct<crt::malloc>(c, static_cast<uint32_t>(source.str().size()) + 1);
	item.text().set(copy.as<int8_t>());
	if (!copy) {
		item.id() = -1;
		return ContextMenu::out_of_memory;
	}
	const Bytes output(c, copy);
	output.at<uint8_t>(0) = 0;
	item.key() = nullptr;
	// Without its '&', unless it is followed by a space; a second '&' stands
	// for itself, and any other letter is the key.
	const Bytes amp = find_char(c, source, '&');
	if (!amp || amp.at<uint8_t>(1) == ' ') {
		output.strcpy(source);
	} else {
		amp.at<uint8_t>(0) = 0;
		output.strcpy(source);
		amp.at<uint8_t>(0) = '&';
		if (amp.at<uint8_t>(1) != '&')
			item.key().set(copy.as<int8_t>() + static_cast<int32_t>(output.str().size()));
		(output + static_cast<uint32_t>(output.str().size())).strcpy(amp + 1);
	}
	if (bar) {
		const gaddr<void> after = copy_string(c, bar + 1);
		item.after_bar().set(after.as<int8_t>());
		if (!after) {
			item.id() = -1;
			return ContextMenu::out_of_memory;
		}
		bar.at<uint8_t>(0) = '|';
	}
	item.flags() = MenuItem::used;
	self.dirty() = 1;
	civ3::direct<civ3::ui::context_menu_measure>(c, self, text.as<const char>());
	++self.rows();
	++self.count();
	int32_t result = ContextMenu::ok;
	if (checked) result = civ3::direct<civ3::ui::context_menu_check>(c,
		self, id);
	if (result == ContextMenu::ok && icon)
		result = civ3::direct<civ3::ui::context_menu_set_state>(c,
			self, id, icon);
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
		const int32_t margin = context_menu_margin(c).get();
		const int32_t border = context_menu_border(c).get();
		int32_t width = self.text_width() + 2 * margin + 2 * border;
		const DrawingFont font = *context_menu_font(c);
		const int32_t row = line_height(font) > self.row_height() ? line_height(font) : self.row_height();
		const int32_t height = self.rows() * row + 2 * border;
		if (width != form_width(c, form) || height != form_height(c, form)) {
			if (width > 1 && (width & 1)) --width;
			civ3::direct<civ3::engine::window_resize>(c, self.as<civ3::Form>(), width, height, 0, 0);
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
	menu_hover(c)[0] = 0;
	menu_hover(c)[1] = 0;
	civ3::direct<civ3::engine::window_move>(c, self.as<civ3::Window>(), u32(x), u32(y));
	const bool own = !form.window().parent();
	// A menu of its own takes the input while no other window has.
	const engine::WindowSystemState input = engine::window_system(c);
	if (own && !input.input_holder()) {
		input.input_holder().set(self.as<civ3::Window>().ptr());
		input.secondary_input_holder() = nullptr;
	}
	open_context_menu(c).set(self);
	self.as<::civ3::Window>().run(c, 1, u32(flag), 0);
	open_context_menu(c) = nullptr;
	if (own) {
		if (civ3::same_place(input.input_holder().get(), self)) {
			input.input_holder() = nullptr;
			self.as<::civ3::Window>().released(c);
		}
		if (civ3::same_place(input.secondary_input_holder().get(), self)) input.secondary_input_holder() = nullptr;
	}
	civ3::direct<civ3::ui::window_close>(c, self.as<civ3::Window>());
	const int32_t chosen = self.chosen();
	if (chosen != -1 && self.owner()) {
		if (!(self.items()[u32(chosen)].flags() & MenuItem::submenu)) {
			const int32_t id = chosen < ContextMenu::capacity && chosen >= 0 ? self.items()[u32(chosen)].id().get() : -1;
			direct<menu_bar_choose>(c, MenuBar(c, self.owner().get().as<MenuBar>()), id);
		} else {
			direct<menu_bar_close>(c, MenuBar(c, self.owner().get().as<MenuBar>()));
		}
	}
	return self.chosen();
}

} // namespace civ3::ui

CIV3_ADAPTER(context_menu_add_item, civ3::ui::context_menu_add_item);
CIV3_ADAPTER(context_menu_add_separator, civ3::ui::context_menu_add_separator);
CIV3_ADAPTER(context_menu_open, civ3::ui::context_menu_open);
