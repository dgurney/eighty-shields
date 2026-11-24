// The context menu's window methods (civ3/include/civ3/ui/context_menu.h):
// its draw and its items' (its slot 0x58), the mouse's moves, presses and
// releases (slots 0x6c, 0x78, 0x7c, and the right button's 0x84 and 0x88,
// which do as the left's) and its keys (slot 0x8c). A rectangle whose
// address they pass on stays where the original's frame has it, 0x10 bytes
// below the entry esp.

#include "platform/guest_rect.h"
#include "civ3/guest/override.h"
#include "civ3/ui/context_menu.h"

#include <cstring>

CIV3_HAND_WRITTEN(surface_line_height);
CIV3_HAND_WRITTEN(surface_set_font);
CIV3_HAND_WRITTEN(surface_set_style0);
CIV3_HAND_WRITTEN(surface_draw_frame_rect);
CIV3_HAND_WRITTEN(surface_hline);
CIV3_HAND_WRITTEN(surface_text_width_n);
CIV3_HAND_WRITTEN(surface_draw_text_left_in_rect);
CIV3_HAND_WRITTEN(surface_draw_text_right_in_rect);
CIV3_HAND_WRITTEN(sprite_draw);
CIV3_HAND_WRITTEN(feedback_on);
CIV3_HAND_WRITTEN(feedback_play);
CIV3_HAND_WRITTEN(game_prepare_screens);
CIV3_HAND_WRITTEN(window_to_screen);
CIV3_HAND_WRITTEN(form_clear);
CIV3_HAND_WRITTEN(form_fill_area);
CIV3_HAND_WRITTEN(form_blit_rect);
CIV3_HAND_WRITTEN(menu_bar_hover);
CIV3_HAND_WRITTEN(context_menu_draw_item);

namespace {

using civ3::ContextMenu;
using civ3::MenuItem;

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
int32_t s32(uint32_t v) { return static_cast<int32_t>(v); }
int32_t rd(rc::Cpu& c, uint32_t a) { return s32(rc::rd32(c.mem, a)); }

// The rectangle local, where the original's frame has it.
constexpr uint32_t rect_depth = 0x10;
civ3::UiRect frame_rect(rc::Cpu& c) { return civ3::UiRect(c, c.esp - rect_depth); }

// The window's look (menu_look's words): its background, the chosen item's
// text and shadow, a disabled one's, the others' shadow and the frame's
// light and dark.
namespace look {
constexpr uint32_t background = 0x00, chosen_text = 0x04, disabled_text = 0x08, shadow = 0x0c, chosen_shadow = 0x10,
                   disabled_shadow = 0x14, light = 0x18, dark = 0x1c;
}
int32_t menu_look(rc::Cpu& c, uint32_t at) { return rd(c, civ3::globals::menu_look + at); }

uint32_t surface_of(ContextMenu self) { return self.addr + civ3::Form::surface_at; }

// The jgl surface's rectangle (its slot 0xd0) into `rect`, where there is
// one; the rectangle is left as it is otherwise.
void surface_rect(rc::Cpu& c, ContextMenu self, civ3::UiRect rect) {
	if (const uint32_t jgl_surface = self.form().surface().jgl_surface())
		civ3::virtual_at(c, rect_depth, jgl_surface, 0xd0, {rect.addr});
}

// A row's height: the menu's, or its surface's line height where that is
// more, which the two orders of the original's test ask for again.
int32_t row_height_after(rc::Cpu& c, ContextMenu self) {
	const int32_t row = self.row_height();
	const int32_t line = s32(civ3::call_method(c, civ3_surface_line_height, surface_of(self)));
	if (row > line) return row;
	return s32(civ3::call_method(c, civ3_surface_line_height, surface_of(self)));
}
int32_t row_height_unless_less(rc::Cpu& c, ContextMenu self) {
	const int32_t row = self.row_height();
	const int32_t line = s32(civ3::call_method(c, civ3_surface_line_height, surface_of(self)));
	if (line <= row) return row;
	return s32(civ3::call_method(c, civ3_surface_line_height, surface_of(self)));
}

// The slot of the shown item at row `row`, or `count` where none is; -1 for
// a separator's.
int32_t item_at_row(ContextMenu self, int32_t row) {
	int32_t k = 0, shown = -1;
	for (; k < self.count(); ++k) {
		if (self.items()[u32(k)].flags() & MenuItem::used) ++shown;
		if (shown == row) break;
	}
	if (k == self.count() || self.items()[u32(k)].flags() & MenuItem::separator) return -1;
	return k;
}

// The menu's chosen item moved from `old` to `chosen`: both drawn anew,
// with the mouse-over sound for a new one.
void change_chosen(rc::Cpu& c, ContextMenu self, int32_t old, int32_t chosen) {
	civ3::call_method(c, civ3_context_menu_draw_item, self.addr, {u32(old), 1});
	if (old == chosen) return;
	if (chosen != -1 && civ3::call(c, civ3_feedback_on))
		civ3::call(c, civ3_feedback_play, {civ3::globals::str_mouseoverleft});
	civ3::call_method(c, civ3_context_menu_draw_item, self.addr, {u32(chosen), 1});
}

// The item under the mouse at `y` chosen and drawn.
void hover(rc::Cpu& c, ContextMenu self, int32_t y) {
	const int32_t old = self.chosen();
	y -= rd(c, civ3::globals::menu_border);
	const int32_t row = y / row_height_after(c, self);
	self.chosen() = row;
	self.chosen() = row < 0 ? -1 : item_at_row(self, row);
	change_chosen(c, self, old, self.chosen());
}

// The text colours of an item: chosen or not, disabled or not, marked.
void set_item_style(rc::Cpu& c, ContextMenu self, MenuItem item, bool chosen, uint32_t flags) {
	int32_t color, shadow;
	if (chosen) {
		if (flags & MenuItem::submenu) {
			color = menu_look(c, look::background);
			shadow = -1;
		} else {
			color = menu_look(c, look::chosen_text);
			shadow = menu_look(c, look::chosen_shadow);
		}
	} else if (flags & MenuItem::submenu) {
		color = menu_look(c, look::disabled_text);
		shadow = menu_look(c, look::disabled_shadow);
	} else if (item.marked() & 1) {
		color = rd(c, civ3::globals::menu_item_colors);
		shadow = rd(c, civ3::globals::menu_item_colors + 4);
	} else {
		color = rd(c, civ3::globals::menu_colors + 4);
		shadow = menu_look(c, look::shadow);
	}
	civ3::method_at(c, rect_depth, civ3_surface_set_style0, surface_of(self), {u32(color), u32(shadow), 2, 2});
}

uint32_t jgl(rc::Cpu& c) { return rc::rd32(c.mem, civ3::globals::jgl); }

int32_t scale(int32_t size, int32_t by, int32_t over) { return s32(u32(size) * u32(by)) / over; }

} // namespace

// An item drawn (0x0061b320, `blit` to the screen too): its row's
// background, its check mark and icon, then a separator's line, or its
// text with its key underlined and what follows its '|' at the right.
CIV3_THISCALL(context_menu_draw_item, 2) {
	const ContextMenu self(c, c.ecx);
	const int32_t index = s32(A(0));
	const uint32_t blit = A(1);
	if (index == -1) return c.eax;
	const MenuItem item = self.items()[u32(index)];
	if (!(item.flags() & MenuItem::used)) return c.eax;
	if (jgl(c)) civ3::virtual_at(c, rect_depth, jgl(c), 0x9c, {1, 1, 1});
	int32_t row = 0;
	for (int32_t k = 0; k < index; ++k)
		if (self.items()[u32(k)].flags() & MenuItem::used) ++row;
	const bool chosen = index == self.chosen();
	const uint32_t flags = item.flags();
	const int32_t height = row_height_unless_less(c, self);
	const civ3::UiRect rect = frame_rect(c);
	surface_rect(c, self, rect);
	const int32_t border = rd(c, civ3::globals::menu_border);
	rect.left() = rect.left() + 2 * border;
	rect.right() = rect.right() - 2 * border;
	const int32_t top = rect.top() + border;
	rect.top() = top + height * row;
	rect.bottom() = top + height + height * row;
	if (blit) civ3::method_at(c, rect_depth, civ3_form_blit_rect, self.addr, {rect.addr});
	const uint32_t key = item.key().get();
	const uint32_t after = item.after_bar().get();
	const uint32_t text = item.text().get();
	if (const uint32_t hook = self.item_hook())
		civ3::call_indirect_at(c, rect_depth, hook, {self.addr, chosen ? 1u : 0u, rect.addr});
	else
		civ3::method_at(c, rect_depth, civ3_form_fill_area, self.addr,
		                {rect.addr, rc::rd32(c.mem, chosen ? civ3::globals::menu_colors : civ3::globals::menu_look)});
	const uint32_t surface = surface_of(self);
	if (flags & MenuItem::checked) {
		const civ3::Sprite mark(c, rc::rd32(c.mem, civ3::globals::check_box_images + 8));
		const int32_t y = (rect.bottom() - mark.height() - rect.top()) / 2 + rect.top();
		civ3::method_at(c, rect_depth, civ3_sprite_draw, mark.addr, {surface, u32(rect.left()), u32(y), 0});
		rect.left() = rect.left() + civ3::Sprite(c, rc::rd32(c.mem, civ3::globals::check_box_images + 8)).width();
	}
	if (flags & MenuItem::has_icon) {
		if (jgl(c))
			civ3::virtual_at(c, rect_depth, jgl(c), 0x9c,
			                 {u32(self.icon_scale_x()), u32(self.icon_scale_y()), u32(self.icon_scale())});
		const civ3::Sprite icon(c, item.icon());
		const int32_t over = self.icon_scale();
		const int32_t h = scale(icon.trimmed_height(), self.icon_scale_y(), over);
		const int32_t centred = (rect.bottom() - h - rect.top()) / 2;
		const int32_t oy = scale(icon.origin_y(), self.icon_scale_y(), over);
		const int32_t y = centred - oy + rect.top();
		const int32_t ox = scale(icon.origin_x(), self.icon_scale_x(), over);
		civ3::method_at(c, rect_depth, civ3_sprite_draw, icon.addr, {surface, u32(rect.left() - ox), u32(y), 0});
		const civ3::Sprite again(c, item.icon());
		rect.left() = rect.left() + scale(again.trimmed_width(), self.icon_scale_x(), self.icon_scale());
		if (jgl(c)) civ3::virtual_at(c, rect_depth, jgl(c), 0x9c, {1, 1, 1});
	}
	set_item_style(c, self, item, chosen, flags);
	if (const uint32_t font = rc::rd32(c.mem, civ3::globals::font_14))
		civ3::method_at(c, rect_depth, civ3_surface_set_font, surface, {font, 0, 0, 0});
	const int32_t margin = rd(c, civ3::globals::menu_margin);
	rect.left() = rect.left() + margin;
	rect.right() = rect.right() - margin;
	if (flags & MenuItem::separator) {
		const int32_t middle = height / 2;
		civ3::method_at(c, rect_depth, civ3_surface_hline, surface,
		                {u32(rect.left()), u32(rect.right()), u32(middle + rect.top()), u32(menu_look(c, look::dark))});
		civ3::method_at(c, rect_depth, civ3_surface_hline, surface,
		                {u32(rect.left()), u32(rect.right()), u32(middle + rect.top() + 1),
		                 u32(menu_look(c, look::light))});
		return c.eax;
	}
	if (text)
		civ3::method_at(c, rect_depth, civ3_surface_draw_text_left_in_rect, surface,
		                {text, rect.addr, static_cast<uint32_t>(std::strlen(civ3::ptr(c, text)))});
	if (key) {
		// The key's letter underlined, below the text's baseline by the
		// font's descent.
		const int32_t inner = rect.bottom() - rect.top();
		const uint32_t color = rc::rd32(c.mem, surface + 0x6c);
		const int32_t descent = rd(c, rc::rd32(c.mem, civ3::globals::font_14) + 0x14);
		const int32_t key_width = s32(civ3::method_at(c, rect_depth, civ3_surface_text_width_n, surface, {key, 1}));
		const int32_t y = rect.bottom() - (inner - height) / 2 - descent;
		const int32_t before = s32(civ3::method_at(c, rect_depth, civ3_surface_text_width_n, surface, {text, key - text}));
		const int32_t x = before + rect.left();
		civ3::method_at(c, rect_depth, civ3_surface_hline, surface, {u32(x), u32(x + key_width), u32(y), color});
	}
	if (after)
		civ3::method_at(c, rect_depth, civ3_surface_draw_text_right_in_rect, surface,
		                {after, rect.addr, static_cast<uint32_t>(std::strlen(civ3::ptr(c, after)))});
	return c.eax;
}

// The draw (slot 0x58): the menu's font, its background and frame (or its
// draw hook's), then each item.
CIV3_THISCALL(context_menu_draw, 0) {
	const ContextMenu self(c, c.ecx);
	if (!rc::rd32(c.mem, civ3::globals::font_14))
		rc::wr32(c.mem, civ3::globals::font_14, rc::rd32(c.mem, civ3::globals::default_font));
	const uint32_t surface = surface_of(self);
	if (civ3::method_at(c, rect_depth, civ3_surface_set_font, surface,
	                    {rc::rd32(c.mem, civ3::globals::font_14), 0, 0, 0}))
		return c.eax;
	const civ3::UiRect rect = frame_rect(c);
	surface_rect(c, self, rect);
	self.item_hook() = rc::rd32(c.mem, civ3::globals::menu_hooks);
	self.draw_hook() = rc::rd32(c.mem, civ3::globals::menu_hooks + 4);
	if (const uint32_t hook = self.draw_hook()) {
		civ3::call_indirect_at(c, rect_depth, hook, {self.addr});
	} else {
		civ3::method_at(c, rect_depth, civ3_form_clear, self.addr, {u32(menu_look(c, look::background))});
		for (int32_t k = 0; k < rd(c, civ3::globals::menu_border); ++k) {
			civ3::method_at(c, rect_depth, civ3_surface_draw_frame_rect, surface,
			                {rect.addr, u32(menu_look(c, look::light)), u32(menu_look(c, look::dark))});
			rect.left() = rect.left() + 1;
			rect.top() = rect.top() + 1;
			rect.right() = rect.right() - 1;
			rect.bottom() = rect.bottom() - 1;
		}
	}
	for (int32_t k = 0; k < self.count(); ++k) civ3::method_at(c, rect_depth, civ3_context_menu_draw_item, self.addr, {u32(k), 0});
	return c.eax;
}

// The chosen item moved from `old` to `chosen` (0x0061b230).
CIV3_THISCALL(context_menu_change_chosen, 2) {
	change_chosen(c, ContextMenu(c, c.ecx), s32(A(0)), s32(A(1)));
	return c.eax;
}

// The item under the mouse at (x, y) chosen (0x0061aa90).
CIV3_THISCALL(context_menu_hover, 2) {
	hover(c, ContextMenu(c, c.ecx), s32(A(1)));
	return c.eax;
}

// The mouse moved (slot 0x6c): over the menu, the item under it chosen;
// off it, none, and the menu bar it drops from told where it is on the
// screen. The window's conversion writes the argument slots, as the
// original's does.
CIV3_THISCALL(context_menu_mouse_move, 2) {
	const ContextMenu self(c, c.ecx);
	const uint32_t jgl_surface = self.form().surface().jgl_surface();
	const uint32_t area = jgl_surface ? civ3::call_virtual(c, jgl_surface, 0xd4) : 0;
	if (civ3::direct<civ3::ui::rect_contains>(c, s32(A(0)), s32(A(1)), civ3::UiRect(c, area))) {
		hover(c, self, s32(A(1)));
		return c.eax;
	}
	if (self.chosen() != -1) {
		self.chosen() = -1;
		civ3::call_virtual(c, self.addr, civ3::Window::refresh_slot);
	}
	if (self.owner()) {
		const uint32_t x = c.esp + 4, y = c.esp + 8;
		civ3::call_method(c, civ3_window_to_screen, self.addr, {x, y});
		return civ3::call_method(c, civ3_menu_bar_hover, self.owner(), {rc::rd32(c.mem, x), rc::rd32(c.mem, y)});
	}
	return 0;
}

// A press (slot 0x78): off the menu, it closes, the screens are made ready
// again and the menu bar it drops from is told of the press at its place
// there.
CIV3_THISCALL(context_menu_mouse_down, 2) {
	const ContextMenu self(c, c.ecx);
	const int32_t x = s32(A(0)), y = s32(A(1));
	const civ3::UiRect rect = frame_rect(c);
	surface_rect(c, self, rect);
	uint32_t result = civ3::platform_at<platform::rect::contains>(c, rect_depth, rect.addr, u32(x), u32(y));
	if (result) return result;
	civ3::virtual_at(c, rect_depth, self.addr, civ3::Window::close_slot);
	result = civ3::call_at(c, rect_depth, civ3_game_prepare_screens);
	self.chosen() = -1;
	if (const uint32_t owner = self.owner()) {
		const civ3::Window bar(c, owner);
		const civ3::Window own = self.form().window();
		const int32_t at_y = own.area_top() - bar.area_top() + y;
		const int32_t at_x = own.area_left() - bar.area_left() + x;
		result = civ3::virtual_at(c, rect_depth, owner, 0x78, {u32(at_x), u32(at_y)});
	}
	return result;
}

// A release (slot 0x7c): over an item, it is chosen and the menu closes,
// but where the item's id is -2 and the menu's hook keeps it open; over
// a separator or no item, none is chosen and the menu is drawn anew.
CIV3_THISCALL(context_menu_mouse_up, 2) {
	const ContextMenu self(c, c.ecx);
	int32_t y = s32(A(1));
	const civ3::UiRect rect = frame_rect(c);
	surface_rect(c, self, rect);
	const uint32_t inside = civ3::platform_at<platform::rect::contains>(c, rect_depth, rect.addr, A(0), u32(y));
	if (!inside) return inside;
	y -= rd(c, civ3::globals::menu_border);
	const int32_t row = y / row_height_after(c, self);
	self.chosen() = row;
	self.chosen() = item_at_row(self, row);
	const int32_t k = self.chosen();
	if (k == -1) return civ3::virtual_at(c, rect_depth, self.addr, civ3::Window::refresh_slot);
	if (k < ContextMenu::capacity && k >= 0 && self.items()[u32(k)].id() == -2) {
		if (const uint32_t hook = self.hook()) {
			if (civ3::call_indirect_at(c, rect_depth, hook, {u32(-2), self.addr}))
				return civ3::virtual_at(c, rect_depth, self.addr, civ3::Window::refresh_slot);
		}
	}
	return civ3::virtual_at(c, rect_depth, self.addr, civ3::Window::close_slot);
}

// The right button's press and release (slots 0x84 and 0x88), the left's.
CIV3_THISCALL(context_menu_right_down, 2) { return civ3::call_virtual(c, c.ecx, 0x78, {A(0), A(1)}); }
CIV3_THISCALL(context_menu_right_up, 2) { return civ3::call_virtual(c, c.ecx, 0x7c, {A(0), A(1)}); }

// A key (slot 0x8c, with the character and the key, its bit 0x40000
// dropped): Return closes the menu with its choice, Escape without one,
// the arrows (and the keypad's 8 and 2) choose the shown item above or
// below, round the ends, and a letter the first enabled item whose key it
// is, upper or lower case, which closes the menu. Other keys go to its
// parent. 1 for a key it took, else 0.
CIV3_THISCALL(context_menu_key_down, 2) {
	const ContextMenu self(c, c.ecx);
	const uint32_t key = A(1) & ~0x40000u;
	// The original keeps the key without the bit in its argument's slot,
	// which it passes on so.
	rc::wr32(c.mem, c.esp + 8, key);
	const int32_t old = self.chosen();
	const auto selectable = [&](int32_t k) {
		const uint32_t flags = self.items()[u32(k)].flags();
		return (flags & MenuItem::used) && !(flags & MenuItem::separator);
	};
	switch (key) {
	case 0x0d:
		civ3::call_virtual(c, self.addr, civ3::Window::end_modal_slot);
		return 1;
	case 0x1b:
		self.chosen() = -1;
		civ3::call_virtual(c, self.addr, civ3::Window::end_modal_slot);
		return 1;
	case 0x26:
	case 0x68: {
		self.chosen() = old > 0 ? old - 1 : self.count() - 1;
		int32_t k = self.chosen();
		while (k >= 0 && !selectable(k)) --k;
		self.chosen() = k < 0 ? -1 : k;
		rc::wr32(c.mem, civ3::globals::menu_keyboard, 1);
		change_chosen(c, self, old, self.chosen());
		return 1;
	}
	case 0x28:
	case 0x62: {
		const int32_t count = self.count();
		self.chosen() = old == count - 1 ? 0 : old + 1;
		int32_t k = self.chosen();
		while (k < count && !selectable(k)) ++k;
		self.chosen() = k == count ? -1 : k;
		rc::wr32(c.mem, civ3::globals::menu_keyboard, 1);
		change_chosen(c, self, old, self.chosen());
		return 1;
	}
	default:
		break;
	}
	const int32_t ch = s32(A(0));
	// The C runtime's toupper and tolower in the C locale, which the game
	// never changes: ASCII letters only.
	const int32_t upper = ch >= 'a' && ch <= 'z' ? ch - 0x20 : ch;
	const int32_t lower = ch >= 'A' && ch <= 'Z' ? ch + 0x20 : ch;
	for (int32_t k = 0; k < self.count(); ++k) {
		const MenuItem item = self.items()[u32(k)];
		if (!(item.flags() & MenuItem::used) || (item.flags() & MenuItem::submenu) || !item.key().get()) continue;
		const int32_t letter = static_cast<int8_t>(rc::rd8(c.mem, item.key().get()));
		if (letter == upper || letter == lower) {
			self.chosen() = k;
			civ3::call_virtual(c, self.addr, civ3::Window::refresh_slot);
			civ3::call_virtual(c, self.addr, civ3::Window::end_modal_slot);
			return 1;
		}
	}
	if (const uint32_t parent = self.form().window().parent())
		civ3::call_virtual(c, parent, 0x8c, {A(0), rc::rd32(c.mem, c.esp + 8)});
	return 0;
}
