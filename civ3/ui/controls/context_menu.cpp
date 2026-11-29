#include "civ3/engine/window_state.h"
#include "civ3/engine/state.h"
#include "civ3/crt/runtime.h"
#include "civ3/engine/window.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/menu_bar.h"
#include "civ3/guest/bytes.h"
#include "civ3/guest/override.h"
#include "civ3/ui/context_menu.h"
#include "civ3/ui/state.h"

namespace civ3::ui {

namespace {

CIV3_GLOBAL(menu_hover, menu_hover, uint32_t[2]);
CIV3_GLOBAL(open_context_menu, menu_open, gaddr<ContextMenu>);

gaddr<void> copy_string(Bytes source) {
	const gaddr<void> block = crt::malloc(static_cast<uint32_t>(source.str().size()) + 1);
	if (block) Bytes(block).strcpy(source);
	return block;
}

Bytes find_char(Bytes text, char ch) {
	const size_t offset = text.str().find(ch);
	return offset == std::string_view::npos ? Bytes(gaddr<char>(nullptr)) : text + static_cast<uint32_t>(offset);
}

int32_t line_height(DrawingFont font) {
	return font.extra_height() >= 0 ? font.baseline_height() + font.extra_height() : font.line_height().get();
}

} // namespace

int32_t context_menu_add_item(ContextMenu self, int32_t id, gaddr<int8_t> text, bool checked, Sprite icon) {
	if (self.count() >= ContextMenu::capacity) return ContextMenu::full;
	if (!text || id == -1) return ContextMenu::bad_argument;
	if (civ3::ui::context_menu_find(self, id) != -1)
		return ContextMenu::full;
	const MenuItem item = self.items()[self.count()];
	item.id() = id;
	item.marked() = 0;
	if (item.text()) return ContextMenu::slot_taken;
	// Temporarily NUL-terminate at '|' to copy prefix before suffix.
	const Bytes source(text);
	const Bytes bar = find_char(source, '|');
	if (bar) bar.at<uint8_t>(0) = 0;
	const gaddr<void> copy = crt::malloc(static_cast<uint32_t>(source.str().size()) + 1);
	item.text().set(copy.as<int8_t>());
	if (!copy) {
		item.id() = -1;
		return ContextMenu::out_of_memory;
	}
	const Bytes output(copy);
	output.at<uint8_t>(0) = 0;
	item.key() = nullptr;
	// Strip '&' mnemonic marker ('&&' escapes literal '&'; '& ' kept verbatim).
	const Bytes amp = find_char(source, '&');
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
		const gaddr<void> after = copy_string(bar + 1);
		item.after_bar().set(after.as<int8_t>());
		if (!after) {
			item.id() = -1;
			return ContextMenu::out_of_memory;
		}
		bar.at<uint8_t>(0) = '|';
	}
	item.flags() = MenuItem::used;
	self.dirty() = 1;
	civ3::ui::context_menu_measure(self, text.as<const char>());
	++self.rows();
	++self.count();
	int32_t result = ContextMenu::ok;
	if (checked) result = civ3::ui::context_menu_check(self, id);
	if (result == ContextMenu::ok && icon)
		result = civ3::ui::context_menu_set_state(self, id, icon);
	return result;
}

int32_t context_menu_add_separator(ContextMenu self, int32_t id) {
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
	const MenuItem item = self.items()[self.count() - 1];
	if (item.text()) return ContextMenu::slot_taken;
	item.id() = id;
	item.flags() = MenuItem::used;
	item.flags() |= MenuItem::separator;
	self.dirty() = 1;
	++self.rows();
	return ContextMenu::ok;
}

int32_t context_menu_open(ContextMenu self, int32_t x, int32_t y, int32_t flag) {
	const Form form = self.form();
	self.run_flag() = flag;
	if (self.dirty()) {
		const int32_t margin = context_menu_margin().get();
		const int32_t border = context_menu_border().get();
		int32_t width = self.text_width() + 2 * margin + 2 * border;
		const DrawingFont font = *context_menu_font();
		const int32_t row = line_height(font) > self.row_height() ? line_height(font) : self.row_height();
		const int32_t height = self.rows() * row + 2 * border;
		if (width != form_width(form) || height != form_height(form)) {
			if (width > 1 && (width & 1)) --width;
			civ3::engine::window_resize(self.as<civ3::Form>(), width, height, 0, 0);
		}
		self.dirty() = 0;
	}
	self.chosen() = -1;
	if (self.style() & ContextMenu::from_right) x -= form_width(form);
	// The getters are called in the original's order, the form's first.
	const auto too_wide = [&] {
		const int32_t w = form_width(form);
		return screen_width() < x + w;
	};
	const auto too_high = [&] {
		const int32_t h = form_height(form);
		return screen_height() < y + h;
	};
	if (!form.window().parent()) {
		++x;
		++y;
		if (too_wide()) x -= form_width(form);
		if (too_high()) y -= form_height(form);
		if (x < 0) x = 0;
		if (y < 0) y = 0;
	} else {
		if (x < 0) x = 0;
		if (y < 0) y = 0;
		if (too_wide()) {
			const int32_t screen = screen_width();
			x = screen - form_width(form);
		}
		if (too_high()) {
			const int32_t screen = screen_height();
			y = screen - form_height(form);
		}
	}
	menu_hover()[0] = 0;
	menu_hover()[1] = 0;
	civ3::engine::window_move(self.as<civ3::Window>(), static_cast<uint32_t>(x), static_cast<uint32_t>(y));
	const bool own = !form.window().parent();
	const engine::WindowSystemState input = engine::window_system();
	if (own && !input.input_holder()) {
		input.input_holder().set(self.as<civ3::Window>().ptr());
		input.secondary_input_holder() = nullptr;
	}
	open_context_menu().set(self);
	self.as<::civ3::Window>().run(1, static_cast<uint32_t>(flag), 0);
	open_context_menu() = nullptr;
	if (own) {
		if (civ3::same_place(input.input_holder().get(), self)) {
			input.input_holder() = nullptr;
			self.as<::civ3::Window>().released();
		}
		if (civ3::same_place(input.secondary_input_holder().get(), self)) input.secondary_input_holder() = nullptr;
	}
	civ3::ui::window_close(self.as<civ3::Window>());
	const int32_t chosen = self.chosen();
	if (chosen != -1 && self.owner()) {
		if (!(self.items()[chosen].flags() & MenuItem::submenu)) {
			const int32_t id = chosen < ContextMenu::capacity && chosen >= 0 ? self.items()[chosen].id().get() : -1;
			menu_bar_choose(MenuBar(self.owner().get().as<MenuBar>()), id);
		} else {
			menu_bar_close(MenuBar(self.owner().get().as<MenuBar>()));
		}
	}
	return self.chosen();
}

} // namespace civ3::ui

