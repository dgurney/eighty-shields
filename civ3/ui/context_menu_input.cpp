#include "civ3/ui/native/menu_bar.h"
#include "civ3/engine/native/form.h"
// The context menu's window methods (civ3/include/civ3/ui/context_menu.h):
// its draw and its items' (its slot 0x58), the mouse's moves, presses and
// releases (slots 0x6c, 0x78, 0x7c, and the right button's 0x84 and 0x88,
// which do as the left's) and its keys (slot 0x8c). A rectangle whose
// address they pass on stays where the original's frame has it, 0x10 bytes
// below the entry esp.

#include "civ3/ui/native/context_menu_input.h"
#include "civ3/engine/native/drawing.h"
#include "civ3/engine/native/feedback.h"
#include "civ3/engine/native/form_fill.h"
#include "civ3/engine/native/message_pump.h"
#include "civ3/engine/native/sprites.h"
#include "civ3/engine/native/surface_drawing.h"
#include "civ3/engine/native/text_alignment.h"
#include "civ3/engine/native/text_markup.h"
#include "civ3/ui/controls.h"
#include "civ3/source_literals.h"
#include "platform/guest_rect.h"
#include "civ3/guest/override.h"
#include "civ3/guest/bytes.h"
#include "civ3/guest/frame.h"
#include "civ3/ui/context_menu.h"
#include "civ3/ui/check_box.h"


namespace {

using civ3::ContextMenu;
using civ3::MenuItem;

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
int32_t s32(uint32_t v) { return static_cast<int32_t>(v); }

// The rectangle local, where the original's frame has it.
constexpr uint32_t rect_depth = 0x10;
civ3::UiRect frame_rect(rc::Cpu& c) { return civ3::Frame(c).local<civ3::UiRect>(rect_depth); }

uint32_t surface_of(ContextMenu self) { return self.addr + civ3::Form::surface_at; }

// The jgl surface's rectangle (its slot 0xd0) into `rect`, where there is
// one; the rectangle is left as it is otherwise.
void surface_rect(rc::Cpu& c, ContextMenu self, civ3::UiRect rect) {
	if (const civ3::JglSurface jgl = civ3::drawing_surface(c, self.form().surface()); jgl)
		jgl.copy_bounds_at(c, rect_depth, civ3::Clip(c, rect.addr));
}

// A row's height: the menu's, or its surface's line height where that is
// more, which the two orders of the original's test ask for again.
int32_t row_height_after(rc::Cpu& c, ContextMenu self) {
	const int32_t row = self.row_height();
	const int32_t line = s32(civ3::direct<civ3::engine::surface_line_height>(c, civ3::Surface(c, surface_of(self))));
	if (row > line) return row;
	return s32(civ3::direct<civ3::engine::surface_line_height>(c, civ3::Surface(c, surface_of(self))));
}
int32_t row_height_unless_less(rc::Cpu& c, ContextMenu self) {
	const int32_t row = self.row_height();
	const int32_t line = s32(civ3::direct<civ3::engine::surface_line_height>(c, civ3::Surface(c, surface_of(self))));
	if (line <= row) return row;
	return s32(civ3::direct<civ3::engine::surface_line_height>(c, civ3::Surface(c, surface_of(self))));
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
	civ3::direct<civ3::ui::context_menu_draw_item>(c, self, old, 1u);
	if (old == chosen) return;
	if (chosen != -1 && civ3::direct<civ3::engine::feedback_on>(c))
		civ3::direct<civ3::engine::feedback_play>(c, ::civ3::source_literals::str_mouseoverleft.ptr().addr);
	civ3::direct<civ3::ui::context_menu_draw_item>(c, self, chosen, 1u);
}

// The item under the mouse at `y` chosen and drawn.
void hover(rc::Cpu& c, ContextMenu self, int32_t y) {
	const int32_t old = self.chosen();
	y -= civ3::context_menu_border(c).get();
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
			color = civ3::the_context_menu_colors(c).background().get();
			shadow = -1;
		} else {
			color = civ3::the_context_menu_colors(c).chosen_text().get();
			shadow = civ3::the_context_menu_colors(c).chosen_shadow().get();
		}
	} else if (flags & MenuItem::submenu) {
		color = civ3::the_context_menu_colors(c).disabled_text().get();
		shadow = civ3::the_context_menu_colors(c).disabled_shadow().get();
	} else if (item.marked() & 1) {
		color = civ3::the_context_menu_marked_colors(c).text().get();
		shadow = civ3::the_context_menu_marked_colors(c).shadow().get();
	} else {
		color = civ3::the_context_menu_selection_colors(c).text().get();
		shadow = civ3::the_context_menu_colors(c).shadow().get();
	}
	civ3::direct_at<civ3::engine::surface_set_style0>(c, rect_depth, civ3::Surface(c, surface_of(self)), u32(color),
		u32(shadow), 2, 2);
}

CIV3_GLOBAL(menu_keyboard, menu_keyboard, uint32_t);

int32_t scale(int32_t size, int32_t by, int32_t over) { return s32(u32(size) * u32(by)) / over; }

} // namespace

// An item drawn (0x0061b320, `blit` to the screen too): its row's
// background, its check mark and icon, then a separator's line, or its
// text with its key underlined and what follows its '|' at the right.
void civ3::ui::context_menu_draw_item(rc::Cpu& c, ContextMenu self, int32_t index, uint32_t blit) {
	if (index == -1) return;
	const MenuItem item = self.items()[u32(index)];
	if (!(item.flags() & MenuItem::used)) return;
	if (const JglObject jgl = *jgl_object_ptr(c); jgl) jgl.set_sprite_scale_at(c, rect_depth, 1u, 1u, 1u);
	int32_t row = 0;
	for (int32_t k = 0; k < index; ++k)
		if (self.items()[u32(k)].flags() & MenuItem::used) ++row;
	const bool chosen = index == self.chosen();
	const uint32_t flags = item.flags();
	const int32_t height = row_height_unless_less(c, self);
	const civ3::UiRect rect = frame_rect(c);
	surface_rect(c, self, rect);
	const int32_t border = civ3::context_menu_border(c).get();
	rect.left() = rect.left() + 2 * border;
	rect.right() = rect.right() - 2 * border;
	const int32_t top = rect.top() + border;
	rect.top() = top + height * row;
	rect.bottom() = top + height + height * row;
	if (blit) civ3::direct_at<civ3::engine::form_blit_rect>(c, rect_depth, civ3::Form(c, self.addr),
		civ3::UiRect(c, rect.addr));
	const uint32_t key = item.key().get();
	const uint32_t after = item.after_bar().get();
	const uint32_t text = item.text().get();
	if (const ContextMenuItemDrawHook hook = self.item_hook(); hook)
		hook.at(c, rect_depth, gaddr<ContextMenu>(self.addr), chosen ? 1u : 0u, rect);
	else
		civ3::direct_at<civ3::engine::form_fill_area>(c, rect_depth, civ3::Form(c, self.addr),
			civ3::UiRect(c, rect.addr),
			u32(chosen ? civ3::the_context_menu_selection_colors(c).background().get()
			                 : civ3::the_context_menu_colors(c).background().get()));
	const uint32_t surface = surface_of(self);
	if (flags & MenuItem::checked) {
		const civ3::Sprite mark = *check_box_marks(c)[2];
		const int32_t y = (rect.bottom() - mark.height() - rect.top()) / 2 + rect.top();
		civ3::direct_at<civ3::engine::sprite_draw>(c, rect_depth, civ3::Sprite(c, mark.addr),
			civ3::Surface(c, surface), u32(rect.left()), u32(y), civ3::Palette(c, 0));
		rect.left() = rect.left() + check_box_marks(c)[2]->width();
	}
	if (flags & MenuItem::has_icon) {
		if (const JglObject jgl = *jgl_object_ptr(c); jgl)
			jgl.set_sprite_scale_at(c, rect_depth, u32(self.icon_scale_x()), u32(self.icon_scale_y()), u32(self.icon_scale()));
		const civ3::Sprite icon(c, item.icon());
		const int32_t over = self.icon_scale();
		const int32_t h = scale(icon.trimmed_height(), self.icon_scale_y(), over);
		const int32_t centred = (rect.bottom() - h - rect.top()) / 2;
		const int32_t oy = scale(icon.origin_y(), self.icon_scale_y(), over);
		const int32_t y = centred - oy + rect.top();
		const int32_t ox = scale(icon.origin_x(), self.icon_scale_x(), over);
		civ3::direct_at<civ3::engine::sprite_draw>(c, rect_depth, civ3::Sprite(c, icon.addr),
			civ3::Surface(c, surface), u32(rect.left() - ox), u32(y), civ3::Palette(c, 0));
		const civ3::Sprite again(c, item.icon());
		rect.left() = rect.left() + scale(again.trimmed_width(), self.icon_scale_x(), self.icon_scale());
		if (const JglObject jgl = *jgl_object_ptr(c); jgl) jgl.set_sprite_scale_at(c, rect_depth, 1u, 1u, 1u);
	}
	set_item_style(c, self, item, chosen, flags);
	if (const uint32_t font = context_menu_font(c).get())
		civ3::direct_at<civ3::engine::surface_set_font>(c, rect_depth, civ3::Surface(c, surface),
			civ3::DrawingFont(c, font), civ3::DrawingFont(c, 0), civ3::DrawingFont(c, 0), civ3::DrawingFont(c, 0));
	const int32_t margin = context_menu_margin(c).get();
	rect.left() = rect.left() + margin;
	rect.right() = rect.right() - margin;
	if (flags & MenuItem::separator) {
		const int32_t middle = height / 2;
		civ3::direct_at<civ3::engine::surface_hline>(c, rect_depth, civ3::Surface(c, surface), u32(rect.left()),
			u32(rect.right()), u32(middle + rect.top()), u32(civ3::the_context_menu_colors(c).frame_dark().get()));
		civ3::direct_at<civ3::engine::surface_hline>(c, rect_depth, civ3::Surface(c, surface), u32(rect.left()),
			u32(rect.right()), u32(middle + rect.top() + 1),
			u32(civ3::the_context_menu_colors(c).frame_light().get()));
		return;
	}
	if (text)
		civ3::direct_at<civ3::engine::surface_draw_text_left_in_rect>(c, rect_depth, civ3::Surface(c, surface),
			text, civ3::Clip(c, rect.addr), Bytes(c, text).str().size());
	if (key) {
		const int32_t inner = rect.bottom() - rect.top();
		const uint32_t color = u32(self.form().surface().text_colors()[0]);
		const int32_t internal_leading = context_menu_font(c)->internal_leading();
		const int32_t key_width = s32(civ3::direct_at<civ3::engine::surface_text_width_n>(c, rect_depth,
			civ3::Surface(c, surface), key, 1));
		const int32_t y = rect.bottom() - (inner - height) / 2 - internal_leading;
		const int32_t before = s32(civ3::direct_at<civ3::engine::surface_text_width_n>(c, rect_depth,
			civ3::Surface(c, surface), text, key - text));
		const int32_t x = before + rect.left();
		civ3::direct_at<civ3::engine::surface_hline>(c, rect_depth, civ3::Surface(c, surface), u32(x),
			u32(x + key_width), u32(y), color);
	}
	if (after)
		civ3::direct_at<civ3::engine::surface_draw_text_right_in_rect>(c, rect_depth, civ3::Surface(c, surface),
			after, civ3::Clip(c, rect.addr), Bytes(c, after).str().size());
}
CIV3_ADAPTER(context_menu_draw_item, civ3::ui::context_menu_draw_item);

// The draw (slot 0x58): the menu's font, its background and frame (or its
// draw hook's), then each item.
void civ3::ui::context_menu_draw(rc::Cpu& c, const civ3::ContextMenu self) {
	if (!context_menu_font(c))
		context_menu_font(c).set(default_font_ptr(c).get());
	const uint32_t surface = surface_of(self);
	if (civ3::direct_at<civ3::engine::surface_set_font>(c, rect_depth, civ3::Surface(c, surface),
		civ3::DrawingFont(c, context_menu_font(c).get()), civ3::DrawingFont(c, 0), civ3::DrawingFont(c, 0),
		civ3::DrawingFont(c, 0)))
		return;
	const civ3::UiRect rect = frame_rect(c);
	surface_rect(c, self, rect);
	const ContextMenuDrawHooks hooks = context_menu_draw_hooks(c);
	self.item_hook() = hooks.item().get();
	self.draw_hook() = hooks.menu().get();
	if (const ContextMenuDrawHook hook = self.draw_hook(); hook) {
		hook.at(c, rect_depth, gaddr<ContextMenu>(self.addr));
	} else {
		civ3::direct_at<civ3::engine::form_clear>(c, rect_depth, civ3::Form(c, self.addr),
			u32(civ3::the_context_menu_colors(c).background().get()));
		for (int32_t k = 0; k < civ3::context_menu_border(c).get(); ++k) {
			civ3::direct_at<civ3::engine::surface_draw_frame_rect>(c, rect_depth, self.form().surface(), civ3::Clip(c, rect.addr),
				u32(civ3::the_context_menu_colors(c).frame_light().get()),
				u32(civ3::the_context_menu_colors(c).frame_dark().get()));
			rect.left() = rect.left() + 1;
			rect.top() = rect.top() + 1;
			rect.right() = rect.right() - 1;
			rect.bottom() = rect.bottom() - 1;
		}
	}
	for (int32_t k = 0; k < self.count(); ++k) civ3::direct_at<context_menu_draw_item>(c, rect_depth, self, k, 0u);
	return;
}
CIV3_ADAPTER(context_menu_draw, civ3::ui::context_menu_draw);

// The chosen item moved from `old` to `chosen` (0x0061b230).
void civ3::ui::context_menu_change_chosen(rc::Cpu& c, ContextMenu self, int32_t old, int32_t chosen) {
	change_chosen(c, self, old, chosen);
}
CIV3_ADAPTER(context_menu_change_chosen, civ3::ui::context_menu_change_chosen);

// The item under the mouse at (x, y) chosen (0x0061aa90).
void civ3::ui::context_menu_hover(rc::Cpu& c, ContextMenu self, int32_t, int32_t y) {
	hover(c, self, y);
}
CIV3_ADAPTER(context_menu_hover, civ3::ui::context_menu_hover);

// The mouse moved (slot 0x6c): over the menu, the item under it chosen;
// off it, none, and the menu bar it drops from told where it is on the
// screen. The window's conversion writes the argument slots, as the
// original's does.
uint32_t civ3::ui::context_menu_mouse_move(rc::Cpu& c, ContextMenu self, int32_t x, int32_t y) {
	const JglSurface jgl = drawing_surface(c, self.form().surface());
	const Clip area = jgl ? jgl.bounds(c) : Clip(c, 0);
	if (civ3::direct<civ3::ui::rect_contains>(c, x, y, UiRect(c, area.addr))) {
		hover(c, self, y);
		return civ3::previous_result(c);
	}
	if (self.chosen() != -1) {
		self.chosen() = -1;
		::civ3::Window(c, self.addr).refresh(c);
	}
	if (self.owner()) {
		const Frame frame(c);
		const Local<int32_t> at_x = frame.arg<int32_t>(0), at_y = frame.arg<int32_t>(1);
		civ3::direct<civ3::engine::window_to_screen>(c, self.form().window(), at_x.ptr().addr, at_y.ptr().addr);
		direct<menu_bar_hover>(c, MenuBar(c, self.owner().get()), at_x.get(), at_y.get());
		return civ3::previous_result(c);
	}
	return 0;
}
CIV3_ADAPTER(context_menu_mouse_move, civ3::ui::context_menu_mouse_move);

// A press (slot 0x78): off the menu, it closes, the screens are made ready
// again and the menu bar it drops from is told of the press at its place
// there.
uint32_t civ3::ui::context_menu_mouse_down(rc::Cpu& c, ContextMenu self, int32_t x, int32_t y) {
	const civ3::UiRect rect = frame_rect(c);
	surface_rect(c, self, rect);
	uint32_t result = civ3::platform_at<platform::rect::contains>(c, rect_depth, rect.addr, u32(x), u32(y));
	if (result) return result;
	::civ3::Window(c, self.addr).close_at(c, rect_depth);
	result = civ3::direct_at<civ3::engine::game_prepare_screens>(c, rect_depth);
	self.chosen() = -1;
	if (const uint32_t owner = self.owner()) {
		const civ3::Window bar(c, owner);
		const civ3::Window own = self.form().window();
		const int32_t at_y = own.area_top() - bar.area_top() + y;
		const int32_t at_x = own.area_left() - bar.area_left() + x;
		result = bar.left_button_down_at(c, rect_depth, at_x, at_y);
	}
	return result;
}
CIV3_ADAPTER(context_menu_mouse_down, civ3::ui::context_menu_mouse_down);

// A release (slot 0x7c): over an item, it is chosen and the menu closes,
// but where the item's id is -2 and the menu's hook keeps it open; over
// a separator or no item, none is chosen and the menu is drawn anew.
uint32_t civ3::ui::context_menu_mouse_up(rc::Cpu& c, ContextMenu self, int32_t x, int32_t y) {
	const civ3::UiRect rect = frame_rect(c);
	surface_rect(c, self, rect);
	const uint32_t inside = civ3::platform_at<platform::rect::contains>(c, rect_depth, rect.addr, u32(x), u32(y));
	if (!inside) return inside;
	y -= civ3::context_menu_border(c).get();
	const int32_t row = y / row_height_after(c, self);
	self.chosen() = row;
	self.chosen() = item_at_row(self, row);
	const int32_t k = self.chosen();
	if (k == -1) return self.form().window().refresh_at(c, rect_depth);
	if (k < ContextMenu::capacity && k >= 0 && self.items()[u32(k)].id() == -2) {
		if (const Code<uint32_t(int32_t, uint32_t)> hook(self.hook().get()); hook) {
			if (hook.at(c, rect_depth, -2, self.addr))
				return self.form().window().refresh_at(c, rect_depth);
		}
	}
	return ::civ3::Window(c, self.addr).close_at(c, rect_depth);
}
CIV3_ADAPTER(context_menu_mouse_up, civ3::ui::context_menu_mouse_up);

// The right button's press and release (slots 0x84 and 0x88), the left's.
uint32_t civ3::ui::context_menu_right_down(rc::Cpu& c, ContextMenu self, int32_t x, int32_t y) {
	return self.form().window().left_button_down(c, x, y);
}
CIV3_ADAPTER(context_menu_right_down, civ3::ui::context_menu_right_down);

uint32_t civ3::ui::context_menu_right_up(rc::Cpu& c, ContextMenu self, int32_t x, int32_t y) {
	return self.mouse_released(c, x, y);
}
CIV3_ADAPTER(context_menu_right_up, civ3::ui::context_menu_right_up);

// A key (slot 0x8c, with the character and the key, its bit 0x40000
// dropped): Return closes the menu with its choice, Escape without one,
// the arrows (and the keypad's 8 and 2) choose the shown item above or
// below, round the ends, and a letter the first enabled item whose key it
// is, upper or lower case, which closes the menu. Other keys go to its
// parent. 1 for a key it took, else 0.
uint32_t civ3::ui::context_menu_key_down(rc::Cpu& c, ContextMenu self, int32_t ch, uint32_t key) {
	key &= ~0x40000u;
	const Local<uint32_t> key_slot = Frame(c).arg<uint32_t>(1);
	// The original keeps the key without the bit in its argument's slot,
	// which it passes on so.
	key_slot.set(key);
	const int32_t old = self.chosen();
	const auto selectable = [&](int32_t k) {
		const uint32_t flags = self.items()[u32(k)].flags();
		return (flags & MenuItem::used) && !(flags & MenuItem::separator);
	};
	switch (key) {
	case 0x0d:
		::civ3::Window(c, self.addr).end_modal(c);
		return 1;
	case 0x1b:
		self.chosen() = -1;
		::civ3::Window(c, self.addr).end_modal(c);
		return 1;
	case 0x26:
	case 0x68: {
		self.chosen() = old > 0 ? old - 1 : self.count() - 1;
		int32_t k = self.chosen();
		while (k >= 0 && !selectable(k)) --k;
		self.chosen() = k < 0 ? -1 : k;
		menu_keyboard(c) = 1;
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
		menu_keyboard(c) = 1;
		change_chosen(c, self, old, self.chosen());
		return 1;
	}
	default:
		break;
	}
	// The C runtime's toupper and tolower in the C locale, which the game
	// never changes: ASCII letters only.
	const int32_t upper = ch >= 'a' && ch <= 'z' ? ch - 0x20 : ch;
	const int32_t lower = ch >= 'A' && ch <= 'Z' ? ch + 0x20 : ch;
	for (int32_t k = 0; k < self.count(); ++k) {
		const MenuItem item = self.items()[u32(k)];
		if (!(item.flags() & MenuItem::used) || (item.flags() & MenuItem::submenu) || !item.key().get()) continue;
		const int32_t letter = item.key()[0].get();
		if (letter == upper || letter == lower) {
			self.chosen() = k;
			::civ3::Window(c, self.addr).refresh(c);
			::civ3::Window(c, self.addr).end_modal(c);
			return 1;
		}
	}
	if (const uint32_t parent = self.form().window().parent())
		Window(c, parent).key_down(c, u32(ch), s32(key_slot.get()));
	return 0;
}
CIV3_ADAPTER(context_menu_key_down, civ3::ui::context_menu_key_down);
