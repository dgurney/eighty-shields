#include "civ3/engine/window_state.h"
#include "civ3/engine/state.h"
#include "civ3/crt/runtime.h"
#include "civ3/engine/window.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/menu_bar.h"
#include "civ3/text.h"
#include "civ3/guest/override.h"
#include "civ3/ui/context_menu.h"
#include "civ3/ui/state.h"

#include <cstring>

namespace civ3::ui {

namespace {

CIV3_GLOBAL(menu_hover, menu_hover, uint32_t[2]);
CIV3_GLOBAL(open_context_menu, menu_open, ContextMenu*);

void* copy_string(const char* source) {
	void* const block = crt::malloc(static_cast<uint32_t>(std::strlen(source)) + 1);
	if (block) cstr::copy((static_cast<char*>(block)), source);
	return block;
}

char* find_char(char* text, char ch) {
	const size_t offset = cstr::view(text).find(ch);
	return offset == std::string_view::npos ? nullptr : text + offset;
}

int32_t line_height(DrawingFont* font) {
	return font->extra_height >= 0 ? font->baseline_height + font->extra_height : font->line_height;
}

} // namespace

} // namespace civ3::ui

int32_t civ3::ContextMenu::add_item(int32_t id, int8_t* text, bool checked, Sprite* icon) {
	ContextMenu* self = this;
	if (self->count >= ContextMenu::capacity) return ContextMenu::full;
	if (!text || id == -1) return ContextMenu::bad_argument;
	if (find(id) != -1)
		return ContextMenu::full;
	MenuItem* item = &self->items[self->count];
	item->id = id;
	item->marked = 0;
	if (item->text) return ContextMenu::slot_taken;
	// Temporarily NUL-terminate at '|' to copy prefix before suffix.
	char* const source = (reinterpret_cast<char*>(text));
	char* const bar = ui::find_char(source, '|');
	if (bar) bar[0] = 0;
	void* const copy = crt::malloc(static_cast<uint32_t>(std::strlen(source)) + 1);
	item->text = static_cast<int8_t*>(copy);
	if (!copy) {
		item->id = -1;
		return ContextMenu::out_of_memory;
	}
	char* const output = (static_cast<char*>(copy));
	output[0] = 0;
	item->key = nullptr;
	// Strip '&' mnemonic marker ('&&' escapes literal '&'; '& ' kept verbatim).
	char* const amp = ui::find_char(source, '&');
	if (!amp || amp[1] == ' ') {
		cstr::copy(output, source);
	} else {
		amp[0] = 0;
		cstr::copy(output, source);
		amp[0] = '&';
		if (amp[1] != '&')
			item->key = static_cast<int8_t*>(copy) + static_cast<int32_t>(std::strlen(output));
		cstr::append(output, amp + 1);
	}
	if (bar) {
		void* const after = ui::copy_string(bar + 1);
		item->after_bar = static_cast<int8_t*>(after);
		if (!after) {
			item->id = -1;
			return ContextMenu::out_of_memory;
		}
		bar[0] = '|';
	}
	item->flags = MenuItem::used;
	self->dirty = 1;
	measure(reinterpret_cast<const char*>(text));
	++self->rows;
	++self->count;
	int32_t result = ContextMenu::ok;
	if (checked) result = check(id);
	if (result == ContextMenu::ok && icon)
		result = set_state(id, icon);
	return result;
}

int32_t civ3::ContextMenu::add_separator(int32_t id) {
	ContextMenu* self = this;
	++self->count;
	if (self->count > ContextMenu::capacity) {
		--self->count;
		return ContextMenu::full;
	}
	if (id == -1) return ContextMenu::bad_argument;
	bool free = false;
	for (uint32_t k = 0; k < ContextMenu::capacity; ++k)
		if (self->items[k].id == -1) {
			free = true;
			break;
		}
	if (!free) return ContextMenu::full;
	MenuItem* item = &self->items[self->count - 1];
	if (item->text) return ContextMenu::slot_taken;
	item->id = id;
	item->flags = MenuItem::used;
	item->flags |= MenuItem::separator;
	self->dirty = 1;
	++self->rows;
	return ContextMenu::ok;
}

int32_t civ3::ContextMenu::run_at(int32_t x, int32_t y, int32_t flag) {
	ContextMenu* self = this;
	Form* form = self;
	self->run_flag = flag;
	if (self->dirty) {
		const int32_t margin = context_menu_margin();
		const int32_t border = context_menu_border();
		int32_t width = self->text_width + 2 * margin + 2 * border;
		DrawingFont* font = context_menu_font();
		const int32_t row = ui::line_height(font) > self->row_height ? ui::line_height(font) : self->row_height;
		const int32_t height = self->rows * row + 2 * border;
		if (width != ui::form_width(form) || height != ui::form_height(form)) {
			if (width > 1 && (width & 1)) --width;
			civ3::engine::window_resize(static_cast<civ3::Form*>(self), width, height, 0, 0);
		}
		self->dirty = 0;
	}
	self->chosen = -1;
	if (self->style & ContextMenu::from_right) x -= ui::form_width(form);
	// The getters are called in the original's order, the form's first.
	const auto too_wide = [&] {
		const int32_t w = ui::form_width(form);
		return ui::screen_width() < x + w;
	};
	const auto too_high = [&] {
		const int32_t h = ui::form_height(form);
		return ui::screen_height() < y + h;
	};
	if (!form->parent) {
		++x;
		++y;
		if (too_wide()) x -= ui::form_width(form);
		if (too_high()) y -= ui::form_height(form);
		if (x < 0) x = 0;
		if (y < 0) y = 0;
	} else {
		if (x < 0) x = 0;
		if (y < 0) y = 0;
		if (too_wide()) {
			const int32_t screen = ui::screen_width();
			x = screen - ui::form_width(form);
		}
		if (too_high()) {
			const int32_t screen = ui::screen_height();
			y = screen - ui::form_height(form);
		}
	}
	ui::menu_hover()[0] = 0;
	ui::menu_hover()[1] = 0;
	civ3::engine::window_move(static_cast<civ3::Window*>(self), static_cast<uint32_t>(x), static_cast<uint32_t>(y));
	const bool own = !form->parent;
	engine::WindowSystemState* input = &engine::window_system();
	if (own && !input->input_holder) {
		input->input_holder = static_cast<civ3::Window*>(self);
		input->secondary_input_holder = nullptr;
	}
	ui::open_context_menu() = self;
	static_cast<::civ3::Window*>(self)->run(1, static_cast<uint32_t>(flag), 0);
	ui::open_context_menu() = nullptr;
	if (own) {
		if (input->input_holder == self) {
			input->input_holder = nullptr;
			static_cast<::civ3::Window*>(self)->released();
		}
		if (input->secondary_input_holder == self) input->secondary_input_holder = nullptr;
	}
	civ3::ui::window_close(static_cast<civ3::Window*>(self));
	const int32_t chosen = self->chosen;
	if (chosen != -1 && self->owner) {
		if (!(self->items[chosen].flags & MenuItem::submenu)) {
			const int32_t id = chosen < ContextMenu::capacity && chosen >= 0 ? self->items[chosen].id : -1;
			reinterpret_cast<ui::MenuBar*>(self->owner)->choose(id);
		} else {
			reinterpret_cast<ui::MenuBar*>(self->owner)->close();
		}
	}
	return self->chosen;
}

