#include "civ3/engine/state.h"
#include "civ3/text.h"
#include "civ3/guest/override.h"
#include "civ3/engine/text.h"
#include "civ3/engine/window.h"
#include "civ3/ui/controls.h"

namespace {
namespace source_literals {

CIV3_STRING(str_menu_gap, "  ");

} // namespace source_literals
} // namespace

#include "civ3/crt/runtime.h"
#include "civ3/ui/context_menu.h"
#include "civ3/ui/check_box.h"
#include "civ3/ui/state.h"

#include <cstring>

namespace civ3::ui {

namespace {

int32_t scale(int32_t size, int32_t by, int32_t over) { return static_cast<int32_t>(static_cast<uint32_t>(size) * static_cast<uint32_t>(by)) / over; }

DrawingFont* menu_font() {
	if (!context_menu_font()) context_menu_font() = default_font();
	return context_menu_font();
}

int32_t text_width(const char* text) {
	return static_cast<int32_t>(civ3::engine::font_text_width(static_cast<civ3::DrawingFont*>(context_menu_font()), text));
}
int32_t text_width(int8_t* text) { return text_width(reinterpret_cast<const char*>(text)); }

int32_t gap_width() { return text_width(::source_literals::str_menu_gap.ptr()); }

void reset_hooks(ContextMenu* self) {
	ContextMenuDrawHooks* hooks = &context_menu_draw_hooks();
	self->item_hook = hooks->item;
	self->draw_hook = hooks->menu;
}

void free_texts(ContextMenu* self, bool forget) {
	for (uint32_t k = 0; k < ContextMenu::capacity; ++k) {
		MenuItem* item = &self->items[k];
		if (item->text) {
			crt::free(static_cast<void*>(item->text));
			item->text = nullptr;
		}
		if (item->after_bar) {
			crt::free(static_cast<void*>(item->after_bar));
			item->after_bar = nullptr;
		}
		if (forget) {
			item->id = -1;
			item->flags = 0;
		}
	}
}

} // namespace

MenuItem* context_menu_item_construct(MenuItem* self) {
	self->clear();
	return self;
}

} // namespace civ3::ui

void civ3::MenuItem::clear() {
	MenuItem* self = this;
	self->id = -1;
	self->text = nullptr;
	self->after_bar = nullptr;
	self->flags = 0;
	self->key = nullptr;
	self->icon = 0;
	self->marked = 0;
}

namespace civ3::ui {

ContextMenu* context_menu_construct(ContextMenu* self) {
	civ3::engine::form_construct(static_cast<civ3::Form*>(self));
	for (uint32_t k = 0; k < ContextMenu::capacity; ++k) context_menu_item_construct(&self->items[k]);
	new (self) civ3::ContextMenu;
	for (uint32_t k = 0; k < ContextMenu::capacity; ++k) self->items[k].clear();
	self->unknown_2178 = 0;
	self->hook = 0;
	self->run_flag = 0;
	self->count = 0;
	self->text_width = 0;
	self->row_height = 0;
	self->chosen = -1;
	self->owner = nullptr;
	self->rows = 0;
	self->dirty = 1;
	self->style = 0;
	self->icon_scale_x = 1;
	self->icon_scale_y = 1;
	self->icon_scale = 1;
	reset_hooks(self);
	return self;
}

} // namespace civ3::ui

void civ3::ContextMenu::destruct() {
	ContextMenu* self = this;
	new (self) civ3::ContextMenu;
	ui::free_texts(self, false);
	self->dirty = 1;
	ui::reset_hooks(self);
	civ3::engine::form_destruct(static_cast<civ3::Form*>(self));
}

void civ3::ContextMenu::delete_instance(uint32_t flags) {
	ContextMenu* self = this;
	destruct();
	if (flags & 1) crt::operator_delete(self);
}

int32_t civ3::ContextMenu::create_menu(Window* owner) {
	ContextMenu* self = this;
	ui::menu_font();
	self->owner = owner;
	const int32_t error = static_cast<int32_t>(civ3::engine::window_create(static_cast<civ3::Form*>(self), 0, 0, 0, 0, nullptr, 0, nullptr, nullptr, nullptr));
	self->markup = 0;
	clear_items();
	self->row_height = 0;
	return error;
}

void civ3::ContextMenu::reset_menu() {
	ContextMenu* self = this;
	clear_items();
	civ3::engine::form_reset(static_cast<civ3::Form*>(self));
	self->chosen = -1;
	self->unknown_2178 = 0;
	self->run_flag = 0;
	self->count = 0;
	self->text_width = 0;
	self->row_height = 0;
	self->owner = nullptr;
	self->rows = 0;
	ui::reset_hooks(self);
}

void civ3::ContextMenu::clear_items() {
	ContextMenu* self = this;
	ui::free_texts(self, true);
	self->unknown_2178 = 0;
	self->count = 0;
	self->rows = 0;
	self->dirty = 1;
}

int32_t civ3::ContextMenu::add_item_and_set_color(int32_t id, int8_t* text, int32_t mark) {
	ContextMenu* self = this;
	add_item(id, text, false, nullptr);
	const int32_t k = find(id);
	if (k == -1) return ContextMenu::no_item;
	self->items[k].marked = mark;
	return ContextMenu::ok;
}

int32_t civ3::ContextMenu::hide(int32_t index) {
	ContextMenu* self = this;
	if (index == -1) return ContextMenu::no_item;
	if (index >= self->count) return ContextMenu::out_of_range;
	MenuItem* item = &self->items[index];
	if (item->flags & MenuItem::used) {
		item->flags &= ~MenuItem::used;
		--self->rows;
	}
	self->dirty = 1;
	return ContextMenu::ok;
}

int32_t civ3::ContextMenu::show(int32_t index) {
	ContextMenu* self = this;
	if (index == -1) return ContextMenu::no_item;
	if (index >= self->count) return ContextMenu::out_of_range;
	MenuItem* item = &self->items[index];
	if (!(item->flags & MenuItem::used)) {
		item->flags |= MenuItem::used;
		++self->rows;
	}
	self->dirty = 1;
	return ContextMenu::ok;
}

int32_t civ3::ContextMenu::disable_item(int32_t id) {
	ContextMenu* self = this;
	const int32_t k = find(id);
	if (k == -1) return ContextMenu::no_item;
	self->items[k].flags |= MenuItem::submenu;
	self->dirty = 1;
	return ContextMenu::ok;
}

int32_t civ3::ContextMenu::check(int32_t id) {
	ContextMenu* self = this;
	const int32_t k = find(id);
	if (k == -1) return ContextMenu::no_item;
	self->items[k].flags |= MenuItem::checked;
	measure_item(k);
	self->dirty = 1;
	return ContextMenu::ok;
}

int32_t civ3::ContextMenu::set_state(int32_t id, Sprite* icon) {
	ContextMenu* self = this;
	const int32_t k = find(id);
	if (k == -1) return ContextMenu::no_item;
	if (!icon) return ContextMenu::bad_argument;
	MenuItem* item = &self->items[k];
	item->icon = icon;
	item->flags |= MenuItem::has_icon;
	measure_item(k);
	const int32_t height = ui::scale(icon->trimmed_height, self->icon_scale_y, self->icon_scale);
	if (self->row_height <= height) self->row_height = height;
	self->dirty = 1;
	return ContextMenu::ok;
}

int32_t civ3::ContextMenu::find(int32_t id) {
	ContextMenu* self = this;
	for (int32_t k = 0; k < ContextMenu::capacity; ++k) {
		const int32_t at = self->items[k].id;
		if (at == -1) break;
		if (at == id) return k;
	}
	return -1;
}

void civ3::ContextMenu::measure_item(int32_t index) {
	ContextMenu* self = this;
	MenuItem* item = &self->items[index];
	int8_t* const text = item->text;
	if (!text) return;
	int32_t before = 0;
	if (item->flags & MenuItem::checked) before = check_box_marks()[2]->width;
	if (item->flags & MenuItem::has_icon)
		before += ui::scale(static_cast<Sprite*>(item->icon)->trimmed_width, self->icon_scale_x, self->icon_scale);
	const int32_t old = self->text_width;
	if (int8_t* const after = item->after_bar) {
		// Measured twice where it is the widest, as the original does.
		const int32_t gap = ui::gap_width();
		const int32_t after_width = ui::text_width(after) + before;
		const int32_t width = ui::text_width(text) + after_width + 2 * gap;
		if (old > width) return;
		const int32_t gap2 = ui::gap_width();
		const int32_t text2 = ui::text_width(item->text) + before;
		self->text_width = ui::text_width(item->after_bar) + text2 + 2 * gap2;
		return;
	}
	if (old > ui::text_width(text) + before) return;
	self->text_width = ui::text_width(item->text) + before;
}

void civ3::ContextMenu::measure(const char* text) {
	ContextMenu* self = this;
	ui::menu_font();
	if (!text) {
		self->text_width = 0;
		for (int32_t k = 0; k < ContextMenu::capacity; ++k) measure_item(k);
		return;
	}
	const auto width = [&] {
		const size_t bar = cstr::view(text).find('|');
		if (bar != std::string_view::npos) {
			const uint32_t length = static_cast<uint32_t>(bar);
			const int32_t head =
			    static_cast<int32_t>(civ3::engine::font_text_width_n(static_cast<civ3::DrawingFont*>(context_menu_font()), text, static_cast<int32_t>(length)));
			const int32_t gap = ui::gap_width();
			return head + 2 * gap + ui::text_width(text + static_cast<int32_t>(length) + 1);
		}
		return ui::text_width(text);
	};
	const int32_t old = self->text_width;
	if (old > width()) return;
	self->text_width = width();
}

int32_t civ3::ContextMenu::get_chosen() {
	ContextMenu* self = this;
	const int32_t k = self->chosen;
	if (k == -1 || self->items[k].flags & MenuItem::submenu) return -1;
	return k;
}

namespace civ3::ui {

void window_dismiss(Window* self) {
	self->end_modal();
	civ3::ui::window_close(self);
}

} // namespace civ3::ui

void civ3::ContextMenu::delete_owned(uint32_t flags) {
	Surface* surface = static_cast<civ3::Surface*>(this);
	static_cast<ContextMenu*>(Form::from_surface(surface))->ContextMenu::delete_instance(flags);
}
