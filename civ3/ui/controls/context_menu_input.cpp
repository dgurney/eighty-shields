#include "civ3/ui/menu_bar.h"
#include "civ3/engine/state.h"
#include "civ3/engine/window.h"
#include "civ3/ui/context_menu.h"
#include "civ3/engine/drawing.h"
#include "civ3/engine/startup.h"
#include "civ3/engine/sprites.h"
#include "civ3/engine/text.h"
#include "civ3/ui/controls.h"
#include "civ3/source_literals.h"
#include "civ3/engine/rectangle.h"
#include "civ3/guest/override.h"
#include "civ3/text.h"
#include "civ3/guest/frame.h"
#include "civ3/ui/check_box.h"
#include "civ3/ui/state.h"

#include <cstring>

namespace {

using civ3::ContextMenu;
using civ3::MenuItem;

civ3::Surface surface_of(ContextMenu self) { return self.form().surface(); }

void surface_rect(ContextMenu self, civ3::UiRect rect) {
	if (const civ3::JglSurface jgl = civ3::drawing_surface(self.form().surface()); jgl)
		jgl.copy_bounds(rect.as<civ3::Clip>());
}

int32_t row_height_after(ContextMenu self) {
	const int32_t row = self.row_height();
	const int32_t line = static_cast<int32_t>(civ3::engine::surface_line_height(surface_of(self)));
	if (row > line) return row;
	return static_cast<int32_t>(civ3::engine::surface_line_height(surface_of(self)));
}
int32_t row_height_unless_less(ContextMenu self) {
	const int32_t row = self.row_height();
	const int32_t line = static_cast<int32_t>(civ3::engine::surface_line_height(surface_of(self)));
	if (line <= row) return row;
	return static_cast<int32_t>(civ3::engine::surface_line_height(surface_of(self)));
}

int32_t item_at_row(ContextMenu self, int32_t row) {
	int32_t k = 0, shown = -1;
	for (; k < self.count(); ++k) {
		if (self.items()[k].flags() & MenuItem::used) ++shown;
		if (shown == row) break;
	}
	if (k == self.count() || self.items()[k].flags() & MenuItem::separator) return -1;
	return k;
}

void change_chosen(ContextMenu self, int32_t old, int32_t chosen) {
	civ3::ui::context_menu_draw_item(self, old, 1u);
	if (old == chosen) return;
	if (chosen != -1 && civ3::engine::feedback_on())
		civ3::engine::feedback_play(::civ3::source_literals::str_mouseoverleft.ptr());
	civ3::ui::context_menu_draw_item(self, chosen, 1u);
}

void hover(ContextMenu self, int32_t y) {
	const int32_t old = self.chosen();
	y -= civ3::context_menu_border().get();
	const int32_t row = y / row_height_after(self);
	self.chosen() = row;
	self.chosen() = row < 0 ? -1 : item_at_row(self, row);
	change_chosen(self, old, self.chosen());
}

void set_item_style(ContextMenu self, MenuItem item, bool chosen, uint32_t flags) {
	int32_t color, shadow;
	if (chosen) {
		if (flags & MenuItem::submenu) {
			color = civ3::the_context_menu_colors().background().get();
			shadow = -1;
		} else {
			color = civ3::the_context_menu_colors().chosen_text().get();
			shadow = civ3::the_context_menu_colors().chosen_shadow().get();
		}
	} else if (flags & MenuItem::submenu) {
		color = civ3::the_context_menu_colors().disabled_text().get();
		shadow = civ3::the_context_menu_colors().disabled_shadow().get();
	} else if (item.marked() & 1) {
		color = civ3::the_context_menu_marked_colors().text().get();
		shadow = civ3::the_context_menu_marked_colors().shadow().get();
	} else {
		color = civ3::the_context_menu_selection_colors().text().get();
		shadow = civ3::the_context_menu_colors().shadow().get();
	}
	civ3::engine::surface_set_style0(surface_of(self), static_cast<uint32_t>(color), static_cast<uint32_t>(shadow), 2, 2);
}

CIV3_GLOBAL(menu_keyboard, menu_keyboard, uint32_t);

int32_t scale(int32_t size, int32_t by, int32_t over) { return static_cast<int32_t>(static_cast<uint32_t>(size) * static_cast<uint32_t>(by)) / over; }

} // namespace

// 0x0061b320
void civ3::ui::context_menu_draw_item(ContextMenu self, int32_t index, uint32_t blit) {
	if (index == -1) return;
	const MenuItem item = self.items()[index];
	if (!(item.flags() & MenuItem::used)) return;
	if (const JglObject jgl = *the_jgl(); jgl) jgl.set_sprite_scale(1u, 1u, 1u);
	int32_t row = 0;
	for (int32_t k = 0; k < index; ++k)
		if (self.items()[k].flags() & MenuItem::used) ++row;
	const bool chosen = index == self.chosen();
	const uint32_t flags = item.flags();
	const int32_t height = row_height_unless_less(self);
	civ3::UiRect::Layout rect_storage{};
	const civ3::UiRect rect = civ3::local_view<civ3::UiRect>(rect_storage);
	surface_rect(self, rect);
	const int32_t border = civ3::context_menu_border().get();
	rect.left() = rect.left() + 2 * border;
	rect.right() = rect.right() - 2 * border;
	const int32_t top = rect.top() + border;
	rect.top() = top + height * row;
	rect.bottom() = top + height + height * row;
	if (blit) civ3::engine::form_blit_rect(self.as<civ3::Form>(), rect);
	const gaddr<int8_t> key = item.key().get();
	const gaddr<int8_t> after = item.after_bar().get();
	const gaddr<int8_t> text = item.text().get();
	if (const ContextMenuItemDrawHook hook = self.item_hook(); hook)
		hook(self.ptr().as<ContextMenu>(), chosen ? 1u : 0u, rect);
	else
		civ3::engine::form_fill_area(self.as<civ3::Form>(), rect, static_cast<uint32_t>(chosen ? civ3::the_context_menu_selection_colors().background().get()
			                 : civ3::the_context_menu_colors().background().get()));
	const civ3::Surface surface = surface_of(self);
	if (flags & MenuItem::checked) {
		const civ3::Sprite mark = *civ3::check_box_marks()[2];
		const int32_t y = (rect.bottom() - mark.height() - rect.top()) / 2 + rect.top();
		civ3::engine::sprite_draw(mark, surface, static_cast<uint32_t>(rect.left()), static_cast<uint32_t>(y), civ3::Palette(0));
		rect.left() = rect.left() + civ3::check_box_marks()[2]->width();
	}
	if (flags & MenuItem::has_icon) {
		if (const JglObject jgl = *the_jgl(); jgl)
			jgl.set_sprite_scale(static_cast<uint32_t>(self.icon_scale_x()), static_cast<uint32_t>(self.icon_scale_y()), static_cast<uint32_t>(self.icon_scale()));
		const civ3::Sprite icon(item.icon());
		const int32_t over = self.icon_scale();
		const int32_t h = scale(icon.trimmed_height(), self.icon_scale_y(), over);
		const int32_t centred = (rect.bottom() - h - rect.top()) / 2;
		const int32_t oy = scale(icon.origin_y(), self.icon_scale_y(), over);
		const int32_t y = centred - oy + rect.top();
		const int32_t ox = scale(icon.origin_x(), self.icon_scale_x(), over);
		civ3::engine::sprite_draw(icon, surface, static_cast<uint32_t>(rect.left() - ox), static_cast<uint32_t>(y), civ3::Palette(0));
		const civ3::Sprite again(item.icon());
		rect.left() = rect.left() + scale(again.trimmed_width(), self.icon_scale_x(), self.icon_scale());
		if (const JglObject jgl = *the_jgl(); jgl) jgl.set_sprite_scale(1u, 1u, 1u);
	}
	set_item_style(self, item, chosen, flags);
	if (const civ3::DrawingFont font = DrawingFont(context_menu_font().get()))
		civ3::engine::surface_set_font(surface, font, civ3::DrawingFont(0), civ3::DrawingFont(0), civ3::DrawingFont(0));
	const int32_t margin = context_menu_margin().get();
	rect.left() = rect.left() + margin;
	rect.right() = rect.right() - margin;
	if (flags & MenuItem::separator) {
		const int32_t middle = height / 2;
		civ3::engine::surface_hline(surface, static_cast<uint32_t>(rect.left()), static_cast<uint32_t>(rect.right()), static_cast<uint32_t>(middle + rect.top()), static_cast<uint32_t>(civ3::the_context_menu_colors().frame_dark().get()));
		civ3::engine::surface_hline(surface, static_cast<uint32_t>(rect.left()), static_cast<uint32_t>(rect.right()), static_cast<uint32_t>(middle + rect.top() + 1), static_cast<uint32_t>(civ3::the_context_menu_colors().frame_light().get()));
		return;
	}
	if (text)
		civ3::engine::surface_draw_text_left_in_rect(surface, text.as<const char>(), rect.as<civ3::Clip>(), static_cast<int32_t>(std::strlen(civ3::chars(text.as<const char>()))));
	if (key) {
		const int32_t inner = rect.bottom() - rect.top();
		const uint32_t color = static_cast<uint32_t>(self.form().surface().text_colors()[0]);
		const int32_t internal_leading = context_menu_font()->internal_leading();
		const int32_t key_width = static_cast<int32_t>(civ3::engine::surface_text_width_n(surface, key.as<const char>(), 1u));
		const int32_t y = rect.bottom() - (inner - height) / 2 - internal_leading;
		const int32_t before = static_cast<int32_t>(civ3::engine::surface_text_width_n(surface, text.as<const char>(), static_cast<uint32_t>(key - text)));
		const int32_t x = before + rect.left();
		civ3::engine::surface_hline(surface, static_cast<uint32_t>(x), static_cast<uint32_t>(x + key_width), static_cast<uint32_t>(y), color);
	}
	if (after)
		civ3::engine::surface_draw_text_right_in_rect(surface, after.as<const char>(), rect.as<civ3::Clip>(), static_cast<int32_t>(std::strlen(civ3::chars(after.as<const char>()))));
}
void civ3::ui::context_menu_draw(const civ3::ContextMenu self) {
	if (!context_menu_font())
		context_menu_font().set(default_font().get());
	const civ3::Surface surface = surface_of(self);
	if (civ3::engine::surface_set_font(surface, civ3::DrawingFont(context_menu_font().get()), civ3::DrawingFont(0), civ3::DrawingFont(0), civ3::DrawingFont(0)))
		return;
	civ3::UiRect::Layout rect_storage{};
	const civ3::UiRect rect = civ3::local_view<civ3::UiRect>(rect_storage);
	surface_rect(self, rect);
	const ContextMenuDrawHooks hooks = context_menu_draw_hooks();
	self.item_hook() = hooks.item().get();
	self.draw_hook() = hooks.menu().get();
	if (const ContextMenuDrawHook hook = self.draw_hook(); hook) {
		hook(self.ptr().as<ContextMenu>());
	} else {
		civ3::engine::form_clear(self.as<civ3::Form>(), static_cast<uint32_t>(civ3::the_context_menu_colors().background().get()));
		for (int32_t k = 0; k < civ3::context_menu_border().get(); ++k) {
			civ3::engine::surface_draw_frame_rect(self.form().surface(), rect.as<civ3::Clip>(), static_cast<uint32_t>(civ3::the_context_menu_colors().frame_light().get()), static_cast<uint32_t>(civ3::the_context_menu_colors().frame_dark().get()));
			rect.left() = rect.left() + 1;
			rect.top() = rect.top() + 1;
			rect.right() = rect.right() - 1;
			rect.bottom() = rect.bottom() - 1;
		}
	}
	for (int32_t k = 0; k < self.count(); ++k) context_menu_draw_item(self, k, 0u);
	return;
}
// 0x0061b230
void civ3::ui::context_menu_change_chosen(ContextMenu self, int32_t old, int32_t chosen) {
	change_chosen(self, old, chosen);
}

// 0x0061aa90
void civ3::ui::context_menu_hover(ContextMenu self, int32_t, int32_t y) {
	hover(self, y);
}

uint32_t civ3::ui::context_menu_mouse_move(ContextMenu self, int32_t x, int32_t y) {
	int32_t x_slot_storage = x;
	int32_t y_slot_storage = y;
	const JglSurface jgl = drawing_surface(self.form().surface());
	const Clip area = jgl ? jgl.bounds() : Clip(0);
	if (civ3::ui::rect_contains(x, y, area.as<UiRect>())) {
		hover(self, y);
		return 0u;
	}
	if (self.chosen() != -1) {
		self.chosen() = -1;
		self.as<::civ3::Window>().refresh();
	}
	if (self.owner()) {

		const Local<int32_t> at_x = civ3::local_view<int32_t>(x_slot_storage), at_y = civ3::local_view<int32_t>(y_slot_storage);
		civ3::engine::window_to_screen(self.form().window(), at_x.ptr(), at_y.ptr());
		menu_bar_hover(MenuBar(self.owner().get().as<MenuBar>()), at_x.get(), at_y.get());
		return 0u;
	}
	return 0;
}
uint32_t civ3::ui::context_menu_mouse_down(ContextMenu self, int32_t x, int32_t y) {
	civ3::UiRect::Layout rect_storage{};
	const civ3::UiRect rect = civ3::local_view<civ3::UiRect>(rect_storage);
	surface_rect(self, rect);
	uint32_t result = civ3::get_rect(rect).contains(static_cast<uint32_t>(x), static_cast<uint32_t>(y));
	if (result) return result;
	self.as<::civ3::Window>().close();
	result = civ3::engine::game_prepare_screens();
	self.chosen() = -1;
	if (const civ3::Window owner = *self.owner()) {
		const civ3::Window bar = owner;
		const civ3::Window own = self.form().window();
		const int32_t at_y = own.area_top() - bar.area_top() + y;
		const int32_t at_x = own.area_left() - bar.area_left() + x;
		result = bar.left_button_down(at_x, at_y);
	}
	return result;
}
uint32_t civ3::ui::context_menu_mouse_up(ContextMenu self, int32_t x, int32_t y) {
	civ3::UiRect::Layout rect_storage{};
	const civ3::UiRect rect = civ3::local_view<civ3::UiRect>(rect_storage);
	surface_rect(self, rect);
	const uint32_t inside = civ3::get_rect(rect).contains(static_cast<uint32_t>(x), static_cast<uint32_t>(y));
	if (!inside) return inside;
	y -= civ3::context_menu_border().get();
	const int32_t row = y / row_height_after(self);
	self.chosen() = row;
	self.chosen() = item_at_row(self, row);
	const int32_t k = self.chosen();
	if (k == -1) return self.form().window().refresh();
	if (k < ContextMenu::capacity && k >= 0 && self.items()[k].id() == -2) {
		if (const Code<uint32_t(int32_t, gaddr<void>)> hook = self.hook().get(); hook) {
			if (hook(-2, self.ptr()))
				return self.form().window().refresh();
		}
	}
	return self.as<::civ3::Window>().close();
}
uint32_t civ3::ui::context_menu_right_down(ContextMenu self, int32_t x, int32_t y) {
	return self.form().window().left_button_down(x, y);
}
uint32_t civ3::ui::context_menu_right_up(ContextMenu self, int32_t x, int32_t y) {
	return self.mouse_released(x, y);
}

uint32_t civ3::ui::context_menu_key_down(ContextMenu self, int32_t ch, uint32_t key) {
	uint32_t key_slot_storage = key;
	key &= ~0x40000u;
	const Local<uint32_t> key_slot = civ3::local_view<uint32_t>(key_slot_storage);
	key_slot.set(key);
	const int32_t old = self.chosen();
	const auto selectable = [&](int32_t k) {
		const uint32_t flags = self.items()[k].flags();
		return (flags & MenuItem::used) && !(flags & MenuItem::separator);
	};
	switch (key) {
	case 0x0d:
		self.as<::civ3::Window>().end_modal();
		return 1;
	case 0x1b:
		self.chosen() = -1;
		self.as<::civ3::Window>().end_modal();
		return 1;
	case 0x26:
	case 0x68: {
		self.chosen() = old > 0 ? old - 1 : self.count() - 1;
		int32_t k = self.chosen();
		while (k >= 0 && !selectable(k)) --k;
		self.chosen() = k < 0 ? -1 : k;
		menu_keyboard() = 1;
		change_chosen(self, old, self.chosen());
		return 1;
	}
	case 0x28:
	case 0x62: {
		const int32_t count = self.count();
		self.chosen() = old == count - 1 ? 0 : old + 1;
		int32_t k = self.chosen();
		while (k < count && !selectable(k)) ++k;
		self.chosen() = k == count ? -1 : k;
		menu_keyboard() = 1;
		change_chosen(self, old, self.chosen());
		return 1;
	}
	default:
		break;
	}
	// ASCII case folding (matches C-locale toupper/tolower).
	const int32_t upper = ch >= 'a' && ch <= 'z' ? ch - 0x20 : ch;
	const int32_t lower = ch >= 'A' && ch <= 'Z' ? ch + 0x20 : ch;
	for (int32_t k = 0; k < self.count(); ++k) {
		const MenuItem item = self.items()[k];
		if (!(item.flags() & MenuItem::used) || (item.flags() & MenuItem::submenu) || !item.key().get()) continue;
		const int32_t letter = item.key()[0].get();
		if (letter == upper || letter == lower) {
			self.chosen() = k;
			self.as<::civ3::Window>().refresh();
			self.as<::civ3::Window>().end_modal();
			return 1;
		}
	}
	if (const Window parent = self.form().window().parent()->as<Window>())
		parent.key_down(static_cast<uint32_t>(ch), static_cast<int32_t>(key_slot.get()));
	return 0;
}
