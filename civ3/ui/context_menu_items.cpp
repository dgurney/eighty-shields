// The context menu's items (civ3/include/civ3/ui/context_menu.h): its
// constructor, destructors and clears, the search of an item by id, the
// items' flags and the measure of their text that its width follows.

#include "civ3/guest/bytes.h"
#include "civ3/guest/override.h"
#include "civ3/engine/native/fonts.h"
#include "civ3/engine/native/form.h"
#include "civ3/engine/native/window_create.h"
#include "civ3/ui/controls.h"

namespace {
namespace source_literals {

CIV3_STRING(str_menu_gap, "  ");

} // namespace source_literals
} // namespace

#include "civ3/crt/runtime.h"
#include "civ3/ui/context_menu.h"
#include "civ3/ui/check_box.h"

#include <cstring>

namespace civ3::ui {

namespace {

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
int32_t s32(uint32_t v) { return static_cast<int32_t>(v); }

// `size` times `by` over `over`, with imul's and idiv's 32 bits.
int32_t scale(int32_t size, int32_t by, int32_t over) { return s32(u32(size) * u32(by)) / over; }

// The menus' font, the default one where none is set yet, which the
// original sets on the way.
gaddr<DrawingFont> menu_font() {
	if (!context_menu_font()) context_menu_font().set(default_font_ptr().get());
	return context_menu_font().get();
}

int32_t text_width(gaddr<const char> text) {
	return s32(civ3::engine::font_text_width(civ3::DrawingFont(context_menu_font().get()), text));
}
// An item's text or what follows its '|'.
int32_t text_width(gaddr<int8_t> text) { return text_width(text.as<const char>()); }

// The gap on each side of an item's text and what follows its '|'.
int32_t gap_width() { return text_width(::source_literals::str_menu_gap.ptr()); }

// The drawing hooks of a new or cleared menu.
void reset_hooks(ContextMenu self) {
	const ContextMenuDrawHooks hooks = context_menu_draw_hooks();
	self.item_hook() = hooks.item().get();
	self.draw_hook() = hooks.menu().get();
}

// Each item's texts freed, as the destructor and the clear free them.
void free_texts(ContextMenu self, bool forget) {
	for (uint32_t k = 0; k < ContextMenu::capacity; ++k) {
		const MenuItem item = self.items()[k];
		if (item.text()) {
			crt::free(gaddr<void>(item.text().get()));
			item.text() = nullptr;
		}
		if (item.after_bar()) {
			crt::free(gaddr<void>(item.after_bar().get()));
			item.after_bar() = nullptr;
		}
		if (forget) {
			item.id() = -1;
			item.flags() = 0;
		}
	}
}

} // namespace

MenuItem context_menu_item_construct(MenuItem self) {
	context_menu_item_clear(self);
	return self;
}

void context_menu_item_clear(MenuItem self) {
	self.id() = -1;
	self.text() = nullptr;
	self.after_bar() = nullptr;
	self.flags() = 0;
	self.key() = nullptr;
	self.icon() = 0;
	self.marked() = 0;
}

ContextMenu context_menu_construct(ContextMenu self) {
	civ3::engine::form_construct(self.as<civ3::Form>());
	for (uint32_t k = 0; k < ContextMenu::capacity; ++k) context_menu_item_construct(self.items()[k]);
	self.form().window().vtable() = CIV3_VTABLE(context_menu_vtable);
	self.form().surface().vtable() = CIV3_VTABLE(context_menu_surface_vtable);
	for (uint32_t k = 0; k < ContextMenu::capacity; ++k) context_menu_item_clear(self.items()[k]);
	self.unknown_2178() = 0;
	self.hook() = 0;
	self.run_flag() = 0;
	self.count() = 0;
	self.text_width() = 0;
	self.row_height() = 0;
	self.chosen() = -1;
	self.owner() = nullptr;
	self.rows() = 0;
	self.dirty() = 1;
	self.style() = 0;
	self.icon_scale_x() = 1;
	self.icon_scale_y() = 1;
	self.icon_scale() = 1;
	reset_hooks(self);
	return self;
}

void context_menu_destruct(ContextMenu self) {
	self.form().window().vtable() = CIV3_VTABLE(context_menu_vtable);
	self.form().surface().vtable() = CIV3_VTABLE(context_menu_surface_vtable);
	free_texts(self, false);
	self.dirty() = 1;
	reset_hooks(self);
	civ3::engine::form_destruct(self.as<civ3::Form>());
}

ContextMenu context_menu_delete(ContextMenu self, uint32_t flags) {
	context_menu_destruct(self);
	if (flags & 1) crt::operator_delete(self.ptr());
	return self;
}

int32_t context_menu_create(ContextMenu self, gaddr<Window> owner) {
	menu_font();
	self.owner() = owner;
	const int32_t error = s32(civ3::engine::window_create(self.as<civ3::Form>(), 0, 0, 0, 0, nullptr, 0, civ3::Window(0), civ3::Window(0), civ3::engine::WindowFrameMetrics(0)));
	self.form().surface().markup() = 0;
	context_menu_clear_items(self);
	self.row_height() = 0;
	return error;
}

void context_menu_reset(ContextMenu self) {
	context_menu_clear_items(self);
	civ3::engine::form_reset(self.as<civ3::Form>());
	self.chosen() = -1;
	self.unknown_2178() = 0;
	self.run_flag() = 0;
	self.count() = 0;
	self.text_width() = 0;
	self.row_height() = 0;
	self.owner() = nullptr;
	self.rows() = 0;
	reset_hooks(self);
}

void context_menu_clear_items(ContextMenu self) {
	free_texts(self, true);
	self.unknown_2178() = 0;
	self.count() = 0;
	self.rows() = 0;
	self.dirty() = 1;
}

int32_t context_menu_add_item_and_set_color(ContextMenu self, int32_t id, gaddr<int8_t> text, int32_t mark) {
	context_menu_add_item(self, id, text, false, Sprite::none());
	const int32_t k = context_menu_find(self, id);
	if (k == -1) return ContextMenu::no_item;
	self.items()[u32(k)].marked() = mark;
	return ContextMenu::ok;
}

int32_t context_menu_hide(ContextMenu self, int32_t index) {
	if (index == -1) return ContextMenu::no_item;
	if (index >= self.count()) return ContextMenu::out_of_range;
	const MenuItem item = self.items()[u32(index)];
	if (item.flags() & MenuItem::used) {
		item.flags() &= ~MenuItem::used;
		--self.rows();
	}
	self.dirty() = 1;
	return ContextMenu::ok;
}

int32_t context_menu_show(ContextMenu self, int32_t index) {
	if (index == -1) return ContextMenu::no_item;
	if (index >= self.count()) return ContextMenu::out_of_range;
	const MenuItem item = self.items()[u32(index)];
	if (!(item.flags() & MenuItem::used)) {
		item.flags() |= MenuItem::used;
		++self.rows();
	}
	self.dirty() = 1;
	return ContextMenu::ok;
}

int32_t context_menu_disable_item(ContextMenu self, int32_t id) {
	const int32_t k = context_menu_find(self, id);
	if (k == -1) return ContextMenu::no_item;
	self.items()[u32(k)].flags() |= MenuItem::submenu;
	self.dirty() = 1;
	return ContextMenu::ok;
}

int32_t context_menu_check(ContextMenu self, int32_t id) {
	const int32_t k = context_menu_find(self, id);
	if (k == -1) return ContextMenu::no_item;
	self.items()[u32(k)].flags() |= MenuItem::checked;
	context_menu_measure_item(self, k);
	self.dirty() = 1;
	return ContextMenu::ok;
}

int32_t context_menu_set_state(ContextMenu self, int32_t id, Sprite icon) {
	const int32_t k = context_menu_find(self, id);
	if (k == -1) return ContextMenu::no_item;
	if (!icon) return ContextMenu::bad_argument;
	const MenuItem item = self.items()[u32(k)];
	item.icon() = icon;
	item.flags() |= MenuItem::has_icon;
	context_menu_measure_item(self, k);
	const int32_t height = scale(icon.trimmed_height(), self.icon_scale_y(), self.icon_scale());
	if (self.row_height() <= height) self.row_height() = height;
	self.dirty() = 1;
	return ContextMenu::ok;
}

int32_t context_menu_find(ContextMenu self, int32_t id) {
	for (int32_t k = 0; k < ContextMenu::capacity; ++k) {
		const int32_t at = self.items()[u32(k)].id();
		if (at == -1) break;
		if (at == id) return k;
	}
	return -1;
}

void context_menu_measure_item(ContextMenu self, int32_t index) {
	const MenuItem item = self.items()[u32(index)];
	const gaddr<int8_t> text = item.text().get();
	if (!text) return;
	// What is drawn before the text: the check mark and the icon.
	int32_t before = 0;
	if (item.flags() & MenuItem::checked) before = check_box_marks()[2]->width();
	if (item.flags() & MenuItem::has_icon)
		before += scale(Sprite(item.icon()).trimmed_width(), self.icon_scale_x(), self.icon_scale());
	const int32_t old = self.text_width();
	if (const gaddr<int8_t> after = item.after_bar().get()) {
		// Measured twice where it is the widest, as the original does.
		const int32_t gap = gap_width();
		const int32_t after_width = text_width(after) + before;
		const int32_t width = text_width(text) + after_width + 2 * gap;
		if (old > width) return;
		const int32_t gap2 = gap_width();
		const int32_t text2 = text_width(item.text().get()) + before;
		self.text_width() = text_width(item.after_bar().get()) + text2 + 2 * gap2;
		return;
	}
	if (old > text_width(text) + before) return;
	self.text_width() = text_width(item.text().get()) + before;
}

void context_menu_measure(ContextMenu self, gaddr<const char> text) {
	menu_font();
	if (!text) {
		self.text_width() = 0;
		for (int32_t k = 0; k < ContextMenu::capacity; ++k) context_menu_measure_item(self, k);
		return;
	}
	const auto width = [&] {
		const size_t bar = Bytes(text).str().find('|');
		if (bar != std::string_view::npos) {
			const uint32_t length = static_cast<uint32_t>(bar);
			const int32_t head =
			    s32(civ3::engine::font_text_width_n(civ3::DrawingFont(context_menu_font().get()), text, static_cast<int32_t>(length)));
			const int32_t gap = gap_width();
			return head + 2 * gap + text_width(text + length + 1);
		}
		return text_width(text);
	};
	const int32_t old = self.text_width();
	if (old > width()) return;
	self.text_width() = width();
}

int32_t context_menu_chosen(ContextMenu self) {
	const int32_t k = self.chosen();
	if (k == -1 || self.items()[u32(k)].flags() & MenuItem::submenu) return -1;
	return k;
}

void window_dismiss(Window self) {
	self.end_modal();
	civ3::ui::window_close(self);
}

} // namespace civ3::ui

// The deleting destructor of the menu's surface part (its vtable's slot 3):
// `this` moved back to the menu.
civ3::ContextMenu civ3::ui::context_menu_surface_delete(Surface surface, uint32_t flags) {
	return context_menu_delete(Form::from_surface(surface).as<ContextMenu>(), flags);
}
