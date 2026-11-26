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
gaddr<DrawingFont> menu_font(rc::Cpu& c) {
	if (!context_menu_font(c)) context_menu_font(c).set(default_font_ptr(c).get());
	return context_menu_font(c).get();
}

int32_t text_width(rc::Cpu& c, gaddr<const char> text) {
	return s32(civ3::direct<civ3::engine::font_text_width>(c, civ3::DrawingFont(c, context_menu_font(c).get()),
		text));
}
// An item's text or what follows its '|'.
int32_t text_width(rc::Cpu& c, gaddr<int8_t> text) { return text_width(c, text.as<const char>()); }

// The gap on each side of an item's text and what follows its '|'.
int32_t gap_width(rc::Cpu& c) { return text_width(c, ::source_literals::str_menu_gap.ptr()); }

// The drawing hooks of a new or cleared menu.
void reset_hooks(rc::Cpu& c, ContextMenu self) {
	const ContextMenuDrawHooks hooks = context_menu_draw_hooks(c);
	self.item_hook() = hooks.item().get();
	self.draw_hook() = hooks.menu().get();
}

// Each item's texts freed, as the destructor and the clear free them.
void free_texts(rc::Cpu& c, ContextMenu self, bool forget) {
	for (uint32_t k = 0; k < ContextMenu::capacity; ++k) {
		const MenuItem item = self.items()[k];
		if (item.text()) {
			direct<crt::free>(c, gaddr<void>(item.text().get()));
			item.text() = nullptr;
		}
		if (item.after_bar()) {
			direct<crt::free>(c, gaddr<void>(item.after_bar().get()));
			item.after_bar() = nullptr;
		}
		if (forget) {
			item.id() = -1;
			item.flags() = 0;
		}
	}
}

} // namespace

MenuItem context_menu_item_construct(rc::Cpu& c, MenuItem self) {
	direct<context_menu_item_clear>(c, self);
	return self;
}

void context_menu_item_clear(rc::Cpu&, MenuItem self) {
	self.id() = -1;
	self.text() = nullptr;
	self.after_bar() = nullptr;
	self.flags() = 0;
	self.key() = nullptr;
	self.icon() = 0;
	self.marked() = 0;
}

ContextMenu context_menu_construct(rc::Cpu& c, ContextMenu self) {
	civ3::direct<civ3::engine::form_construct>(c, self.as<civ3::Form>());
	for (uint32_t k = 0; k < ContextMenu::capacity; ++k) direct<context_menu_item_construct>(c, self.items()[k]);
	self.form().window().vtable() = CIV3_VTABLE(context_menu_vtable);
	self.form().surface().vtable() = CIV3_VTABLE(context_menu_surface_vtable);
	for (uint32_t k = 0; k < ContextMenu::capacity; ++k) direct<context_menu_item_clear>(c, self.items()[k]);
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
	reset_hooks(c, self);
	return self;
}

void context_menu_destruct(rc::Cpu& c, ContextMenu self) {
	self.form().window().vtable() = CIV3_VTABLE(context_menu_vtable);
	self.form().surface().vtable() = CIV3_VTABLE(context_menu_surface_vtable);
	free_texts(c, self, false);
	self.dirty() = 1;
	reset_hooks(c, self);
	civ3::direct<civ3::engine::form_destruct>(c, self.as<civ3::Form>());
}

ContextMenu context_menu_delete(rc::Cpu& c, ContextMenu self, uint32_t flags) {
	direct<context_menu_destruct>(c, self);
	if (flags & 1) direct<crt::operator_delete>(c, self.ptr());
	return self;
}

int32_t context_menu_create(rc::Cpu& c, ContextMenu self, gaddr<Window> owner) {
	menu_font(c);
	self.owner() = owner;
	const int32_t error = s32(civ3::direct<civ3::engine::window_create>(c, self.as<civ3::Form>(), 0, 0, 0, 0, nullptr,
		0, civ3::Window(c, 0), civ3::Window(c, 0), civ3::engine::WindowFrameMetrics(c, 0)));
	self.form().surface().markup() = 0;
	direct<context_menu_clear_items>(c, self);
	self.row_height() = 0;
	return error;
}

void context_menu_reset(rc::Cpu& c, ContextMenu self) {
	direct<context_menu_clear_items>(c, self);
	civ3::direct<civ3::engine::form_reset>(c, self.as<civ3::Form>());
	self.chosen() = -1;
	self.unknown_2178() = 0;
	self.run_flag() = 0;
	self.count() = 0;
	self.text_width() = 0;
	self.row_height() = 0;
	self.owner() = nullptr;
	self.rows() = 0;
	reset_hooks(c, self);
}

void context_menu_clear_items(rc::Cpu& c, ContextMenu self) {
	free_texts(c, self, true);
	self.unknown_2178() = 0;
	self.count() = 0;
	self.rows() = 0;
	self.dirty() = 1;
}

int32_t context_menu_add_item_and_set_color(rc::Cpu& c, ContextMenu self, int32_t id, gaddr<int8_t> text,
                                            int32_t mark) {
	direct<context_menu_add_item>(c, self, id, text, false, Sprite::none(c));
	const int32_t k = direct<context_menu_find>(c, self, id);
	if (k == -1) return ContextMenu::no_item;
	self.items()[u32(k)].marked() = mark;
	return ContextMenu::ok;
}

int32_t context_menu_hide(rc::Cpu&, ContextMenu self, int32_t index) {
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

int32_t context_menu_show(rc::Cpu&, ContextMenu self, int32_t index) {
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

int32_t context_menu_disable_item(rc::Cpu& c, ContextMenu self, int32_t id) {
	const int32_t k = direct<context_menu_find>(c, self, id);
	if (k == -1) return ContextMenu::no_item;
	self.items()[u32(k)].flags() |= MenuItem::submenu;
	self.dirty() = 1;
	return ContextMenu::ok;
}

int32_t context_menu_check(rc::Cpu& c, ContextMenu self, int32_t id) {
	const int32_t k = direct<context_menu_find>(c, self, id);
	if (k == -1) return ContextMenu::no_item;
	self.items()[u32(k)].flags() |= MenuItem::checked;
	direct<context_menu_measure_item>(c, self, k);
	self.dirty() = 1;
	return ContextMenu::ok;
}

int32_t context_menu_set_state(rc::Cpu& c, ContextMenu self, int32_t id, Sprite icon) {
	const int32_t k = direct<context_menu_find>(c, self, id);
	if (k == -1) return ContextMenu::no_item;
	if (!icon) return ContextMenu::bad_argument;
	const MenuItem item = self.items()[u32(k)];
	item.icon() = icon;
	item.flags() |= MenuItem::has_icon;
	direct<context_menu_measure_item>(c, self, k);
	const int32_t height = scale(icon.trimmed_height(), self.icon_scale_y(), self.icon_scale());
	if (self.row_height() <= height) self.row_height() = height;
	self.dirty() = 1;
	return ContextMenu::ok;
}

int32_t context_menu_find(rc::Cpu&, ContextMenu self, int32_t id) {
	for (int32_t k = 0; k < ContextMenu::capacity; ++k) {
		const int32_t at = self.items()[u32(k)].id();
		if (at == -1) break;
		if (at == id) return k;
	}
	return -1;
}

void context_menu_measure_item(rc::Cpu& c, ContextMenu self, int32_t index) {
	const MenuItem item = self.items()[u32(index)];
	const gaddr<int8_t> text = item.text().get();
	if (!text) return;
	// What is drawn before the text: the check mark and the icon.
	int32_t before = 0;
	if (item.flags() & MenuItem::checked) before = check_box_marks(c)[2]->width();
	if (item.flags() & MenuItem::has_icon)
		before += scale(Sprite(c, item.icon()).trimmed_width(), self.icon_scale_x(), self.icon_scale());
	const int32_t old = self.text_width();
	if (const gaddr<int8_t> after = item.after_bar().get()) {
		// Measured twice where it is the widest, as the original does.
		const int32_t gap = gap_width(c);
		const int32_t after_width = text_width(c, after) + before;
		const int32_t width = text_width(c, text) + after_width + 2 * gap;
		if (old > width) return;
		const int32_t gap2 = gap_width(c);
		const int32_t text2 = text_width(c, item.text().get()) + before;
		self.text_width() = text_width(c, item.after_bar().get()) + text2 + 2 * gap2;
		return;
	}
	if (old > text_width(c, text) + before) return;
	self.text_width() = text_width(c, item.text().get()) + before;
}

void context_menu_measure(rc::Cpu& c, ContextMenu self, gaddr<const char> text) {
	menu_font(c);
	if (!text) {
		self.text_width() = 0;
		for (int32_t k = 0; k < ContextMenu::capacity; ++k) direct<context_menu_measure_item>(c, self, k);
		return;
	}
	const auto width = [&] {
		const size_t bar = Bytes(c, text).str().find('|');
		if (bar != std::string_view::npos) {
			const uint32_t length = static_cast<uint32_t>(bar);
			const int32_t head =
			    s32(civ3::direct<civ3::engine::font_text_width_n>(c,
				    civ3::DrawingFont(c, context_menu_font(c).get()), text, static_cast<int32_t>(length)));
			const int32_t gap = gap_width(c);
			return head + 2 * gap + text_width(c, text + length + 1);
		}
		return text_width(c, text);
	};
	const int32_t old = self.text_width();
	if (old > width()) return;
	self.text_width() = width();
}

int32_t context_menu_chosen(rc::Cpu&, ContextMenu self) {
	const int32_t k = self.chosen();
	if (k == -1 || self.items()[u32(k)].flags() & MenuItem::submenu) return -1;
	return k;
}

void window_dismiss(rc::Cpu& c, Window self) {
	self.end_modal(c);
	civ3::direct<civ3::ui::window_close>(c, self);
}

} // namespace civ3::ui

CIV3_ADAPTER(context_menu_item_construct, civ3::ui::context_menu_item_construct);
CIV3_ADAPTER(context_menu_item_clear, civ3::ui::context_menu_item_clear);
CIV3_ADAPTER(context_menu_construct, civ3::ui::context_menu_construct);
CIV3_ADAPTER(context_menu_destruct, civ3::ui::context_menu_destruct);
CIV3_ADAPTER(context_menu_delete, civ3::ui::context_menu_delete);
CIV3_ADAPTER(context_menu_make_window, civ3::ui::context_menu_create);
CIV3_ADAPTER(context_menu_reset, civ3::ui::context_menu_reset);
CIV3_ADAPTER(context_menu_clear_items, civ3::ui::context_menu_clear_items);
CIV3_ADAPTER(context_menu_add_item_and_set_color, civ3::ui::context_menu_add_item_and_set_color);
CIV3_ADAPTER(context_menu_hide, civ3::ui::context_menu_hide);
CIV3_ADAPTER(context_menu_show, civ3::ui::context_menu_show);
CIV3_ADAPTER(context_menu_disable_item, civ3::ui::context_menu_disable_item);
CIV3_ADAPTER(context_menu_check, civ3::ui::context_menu_check);
CIV3_ADAPTER(context_menu_set_state, civ3::ui::context_menu_set_state);
CIV3_ADAPTER(context_menu_find, civ3::ui::context_menu_find);
CIV3_ADAPTER(context_menu_measure_item, civ3::ui::context_menu_measure_item);
CIV3_ADAPTER(context_menu_measure, civ3::ui::context_menu_measure);
CIV3_ADAPTER(context_menu_chosen, civ3::ui::context_menu_chosen);
CIV3_ADAPTER(window_dismiss, civ3::ui::window_dismiss);

// The deleting destructor of the menu's surface part (its vtable's slot 3):
// `this` moved back to the menu.
civ3::ContextMenu civ3::ui::context_menu_surface_delete(rc::Cpu& c, Surface surface, uint32_t flags) {
	return direct<context_menu_delete>(c, Form::from_surface(surface).as<ContextMenu>(), flags);
}
CIV3_ADAPTER(context_menu_surface_delete, civ3::ui::context_menu_surface_delete);
