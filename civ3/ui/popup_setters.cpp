// The popup's setters: its buttons' texts and tooltips, the default OK and
// Cancel labels, its title, a line of its list, the choices' row size and
// selection, and its place.
#include "civ3/guest/frame.h"
#include "civ3/guest/bytes.h"
#include "civ3/engine/window_graphics.h"
#include "civ3/engine/native/sprites.h"
#include "civ3/net/layer_globals.h"
#include "civ3/engine/native/form.h"
#include "civ3/engine/native/window_helpers.h"
#include "civ3/ui/native/popup_setters.h"
#include "civ3/ui/check_box.h"
#include "civ3/ui/native/popup_choices_parts.h"
#include "civ3/ui/source_literals.h"
#include "civ3/crt/runtime.h"
#include "civ3/guest/override.h"
#include "civ3/ui/list_box.h"
#include "civ3/ui/popup.h"

#include <cstring>

namespace {

namespace crt = civ3::crt;
using civ3::Popup;

using civ3::Bytes;
using civ3::gaddr;

uint32_t length(gaddr<const char> text) {
	return static_cast<uint32_t>(Bytes(text).str().size()) + 1;
}

// Title and label strings are malloc blocks. The tooltip strings use
// operator new, and a null tooltip clears the existing one.
template <class Cell>
uint32_t set_copy(Cell cell, gaddr<const char> text, uint32_t full) {
	if (!text) return 3;
	if (const gaddr<int8_t> old = cell.get()) {
		crt::free(old);
		cell.set(nullptr);
	}
	const uint32_t size = length(text);
	const civ3::gaddr<void> copy = crt::malloc(size);
	cell.set(copy.as<int8_t>());
	if (!copy) return full;
	Bytes(copy).copy(Bytes(text), size);
	return 0;
}

uint32_t set_new_copy(civ3::Ptr<civ3::Field<int8_t>> cell, gaddr<const char> text) {
	if (const gaddr<int8_t> old = cell.get()) {
		crt::operator_delete(old);
		cell = nullptr;
	}
	if (!text) return 0;
	const uint32_t size = length(text);
	const civ3::gaddr<void> copy = crt::operator_new(size);
	cell.set(copy.as<int8_t>());
	if (!copy) return 4;
	Bytes(copy).copy(Bytes(text), size);
	return 0;
}

// A row size, half as much again on a screen 1024 or more wide for a popup
// of its own (no owner) without flag 0x400.
int32_t scaled(Popup p, int32_t value) {
	if (p.owner() || p.flags() & 0x400) return value;
	const civ3::Ptr<civ3::engine::WindowGraphics> jgl = civ3::engine::window_graphics();
	if (!jgl || static_cast<int32_t>((*jgl).width()) < 0x400) return value;
	return 3 * value / 2;
}

} // namespace

uint32_t civ3::ui::popup_set_ok_button_text(Popup p, gaddr<const char> text) {
	return set_copy(p.ok_text(), text, 5);
}
uint32_t civ3::ui::popup_set_cancel_button_text(Popup p, gaddr<const char> text) {
	return set_copy(p.cancel_text(), text, 5);
}
uint32_t civ3::ui::popup_set_ok_tooltip(Popup p, gaddr<const char> text) {
	return set_new_copy(p.ok_tooltip(), text);
}
uint32_t civ3::ui::popup_set_cancel_tooltip(Popup p, gaddr<const char> text) {
	return set_new_copy(p.cancel_tooltip(), text);
}
uint32_t civ3::ui::popup_set_ok_text(gaddr<const char> text) { return set_copy(popup_ok_label(), text, 5); }
uint32_t civ3::ui::popup_set_cancel_text(gaddr<const char> text) { return set_copy(popup_cancel_label(), text, 4); }
uint32_t civ3::ui::popup_set_title(Popup p, gaddr<const char> text) {
	return set_copy(p.title(), text, 4);
}
// The #BUTTON directive calls this at 0x0061119f. The list holds labels
// so popup_show can create and place their buttons with OK and Cancel.
uint32_t civ3::ui::popup_add_script_button(Popup p, gaddr<const char> text) {
	if (!text) return 3;
	const NameList list = p.script_button_labels();
	list.name().set(text.as<int8_t>());
	list.unknown_20() = 0;
	list.tag() = 0;
	if (name_list_add(list, 0)) return 1;
	++p.script_button_count();
	return 0;
}
// The choices' row spacing (their list part's height) and row height (its
// width), scaled.
uint32_t civ3::ui::popup_set_choice_spacing(Popup p, int32_t value) {
	const int32_t v = scaled(p, value);
	p.choices_part().height() = v;
	return static_cast<uint32_t>(v);
}
uint32_t civ3::ui::popup_set_choice_height(Popup p, int32_t value) {
	const int32_t v = scaled(p, value);
	p.choices_part().width() = v;
	return static_cast<uint32_t>(v);
}
// Where it wants to be shown; 0x2000 keeps a coordinate.
uint32_t civ3::ui::popup_set_position(Popup p, int32_t x, int32_t y) {
	if (x != Popup::keep) p.want_x() = x;
	if (y != Popup::keep) p.want_y() = y;
	return static_cast<uint32_t>(y);
}
// The check box choices' selection.
uint32_t civ3::ui::popup_set_checked(Popup p, uint32_t checked) {
	check_box_set_checked(p.choices_check_box(), checked);
	return 0u;
}
uint32_t civ3::ui::popup_checked(Popup p) {
	return static_cast<uint32_t>(p.choices_check_box().base().selected().get());
}
// ------------------------------------------------------------ the popups' defaults

// The popups' fonts: their text's four (the main one kept where its jgl
// font is missing) and their buttons' three. 3 without a main font.
uint32_t civ3::ui::popup_set_default_fonts(DrawingFont main, gaddr<DrawingFont> second, gaddr<DrawingFont> third, gaddr<DrawingFont> fourth) {
	if (!main) return 3;
	const Array<Ptr<DrawingFont>, 4> fonts = popup_fonts();
	if (main.jgl_font()) fonts[0].set(main);
	fonts[1].set(second);
	fonts[2].set(third);
	fonts[3].set(fourth);
	return 0;
}
uint32_t civ3::ui::popup_set_heading_fonts(DrawingFont main, gaddr<DrawingFont> second, gaddr<DrawingFont> third) {
	if (!main) return 3;
	const Array<Ptr<DrawingFont>, 3> fonts = popup_button_fonts();
	if (main.jgl_font()) fonts[0].set(main);
	fonts[1].set(second);
	fonts[2].set(third);
	return 0;
}
namespace {
// Text style `k` of a table of colours, shadows' colours and shadows'
// offsets of `n` styles each: (colour, shadow, dx, dy).
uint32_t set_text_style(civ3::PopupDefaults styles, uint32_t k, uint32_t color, uint32_t shadow, uint32_t dx, uint32_t dy) {
	styles.text_colors()[k] = color;
	styles.text_shadow_colors()[k] = shadow;
	styles.text_shadow_dx()[k] = dx;
	styles.text_shadow_dy()[k] = dy;
	return dy;
}
uint32_t set_button_style(civ3::PopupDefaults styles, uint32_t k, uint32_t color, uint32_t shadow, uint32_t dx, uint32_t dy) {
	styles.button_text_colors()[k].value() = static_cast<uint8_t>(color);
	styles.button_shadow_colors()[k] = shadow;
	styles.button_shadow_dx()[k] = dx;
	styles.button_shadow_dy()[k] = dy;
	return dy;
}
} // namespace

uint32_t civ3::ui::popup_set_text_style0(uint32_t color, uint32_t shadow, uint32_t dx, uint32_t dy) {
	return set_text_style(popup_defaults(), 0, color, shadow, dx, dy);
}
uint32_t civ3::ui::popup_set_text_style1(uint32_t color, uint32_t shadow, uint32_t dx, uint32_t dy) {
	return set_text_style(popup_defaults(), 1, color, shadow, dx, dy);
}
uint32_t civ3::ui::popup_set_text_style2(uint32_t color, uint32_t shadow, uint32_t dx, uint32_t dy) {
	return set_text_style(popup_defaults(), 2, color, shadow, dx, dy);
}
uint32_t civ3::ui::popup_set_text_style3(uint32_t color, uint32_t shadow, uint32_t dx, uint32_t dy) {
	return set_text_style(popup_defaults(), 3, color, shadow, dx, dy);
}
uint32_t civ3::ui::popup_set_button_style0(uint32_t color, uint32_t shadow, uint32_t dx, uint32_t dy) {
	return set_button_style(popup_defaults(), 0, color, shadow, dx, dy);
}
uint32_t civ3::ui::popup_set_button_style1(uint32_t color, uint32_t shadow, uint32_t dx, uint32_t dy) {
	return set_button_style(popup_defaults(), 1, color, shadow, dx, dy);
}
uint32_t civ3::ui::popup_set_button_style2(uint32_t color, uint32_t shadow, uint32_t dx, uint32_t dy) {
	return set_button_style(popup_defaults(), 2, color, shadow, dx, dy);
}
// Whether no popup is being shown (the depth's reset word is 0).
// game_popup_poll restores the popup as the receiver before each tail
// jump to this method (0x0049f4a5, 0x0049f4c5, 0x0049f4e5, 0x0049f4f2).
uint32_t civ3::ui::popup_none_shown(Popup) { return popup_depth_reset().get() == 0; }
// The popups' defaults as the startup gives them: the engine's font, then
// "Cancel" and "OK"; and their release.
uint32_t civ3::ui::popup_defaults_init() {
	const gaddr<civ3::DrawingFont> font = default_font_ptr().get();
	popup_fonts()[0].set(font);
	popup_button_fonts()[0].set(font);
	popup_set_cancel_text(::civ3::source_literals::str_cancel.ptr());
	popup_set_ok_text(::civ3::source_literals::str_ok.ptr());
	return 0;
}
void civ3::ui::popup_defaults_release() {
	popup_fonts()[0] = nullptr;
	popup_button_fonts()[0] = nullptr;
	for (const auto& label : {popup_ok_label(), popup_cancel_label()}) {
		if (label) {
			crt::free(gaddr<void>(label.get()));
			label.set(0);
		}
	}
}
// The popup scripts' folder, of up to 0x4f bytes: 0, or 3 for none or a
// longer one.
uint32_t civ3::ui::script_set_path(gaddr<const char> path) {
	if (!path) return 3;
	const uint32_t size = length(path);
	if (size - 1 > 0x4f) return 3;
	civ3::bytes_of(civ3::script_path()).copy(Bytes(path), size);
	return 0;
}
// ------------------------------------------------------------ small methods

namespace {
constexpr uint32_t movable_flag = 0x4000, fixed_flag = 0x2000000;
}

// Whether the popup can be dragged (no flag 0x4000), as its vtable's two
// queries give it, of two arguments and of one.
uint32_t civ3::ui::popup_movable2(const civ3::Popup self, uint32_t, uint32_t) { return self.flags() & movable_flag ? 0 : 1; }
uint32_t civ3::ui::popup_movable1(const civ3::Popup self, uint32_t) { return self.flags() & movable_flag ? 0 : 1; }
// The hit test of a point: nothing for a fixed popup, else the window's.
uint32_t civ3::ui::popup_hit_test(Popup p, int32_t x, int32_t y) {
	if (p.flags() & fixed_flag) return 0;
	return engine::window_hit_frame(p.form().window(), x, y);
}
// Its choices' three radio button sprites (+0x14cc), and two more words
// (+0x14e0, +0x14e4), which the game popup's form passes on.
civ3::Sprite civ3::ui::popup_set_choices_radio_sprites(Popup p, Sprite first, Sprite second, Sprite third) {
	const Array<Ptr<Sprite>, 3> sprites = p.choices_storage().radio().images();
	sprites[0] = first;
	sprites[1] = second;
	sprites[2] = third;
	return third;
}
uint32_t civ3::ui::popup_set_choices_word_14e0(Popup p, uint32_t value) {
	p.choices_storage().radio().hover_color() = value;
	return value;
}
uint32_t civ3::ui::popup_set_choices_word_14e4(Popup p, uint32_t value) {
	p.choices_storage().radio().chosen_color() = value;
	return value;
}
// The list part's flags 1 and 2, set or cleared.
uint32_t civ3::ui::list_part_set_flag1(ListBoxBase list, uint32_t enabled) {
	const uint32_t old = list.flags();
	const uint32_t value = enabled ? old | 1 : old & ~1u;
	list.flags() = value;
	return value;
}
uint32_t civ3::ui::list_part_set_flag2(ListBoxBase list, uint32_t enabled) {
	const uint32_t old = list.flags();
	const uint32_t value = enabled ? old | 2 : old & ~2u;
	list.flags() = value;
	return value;
}
// ------------------------------------------------------------ the popups' owner and factory

// The window the popups are shown over, its place and its size.
uint32_t civ3::ui::popup_set_owner(gaddr<Window> window, int32_t x, int32_t y, int32_t width, int32_t height) {
	const PopupOwner owner = popup_owner();
	owner.window() = window;
	owner.x() = static_cast<uint32_t>(x);
	owner.y() = static_cast<uint32_t>(y);
	popup_owner_size()[0] = static_cast<uint32_t>(width);
	popup_owner_size()[1] = static_cast<uint32_t>(height);
	return static_cast<uint32_t>(width);
}
// A new popup of operator new, constructed, or null without room.
civ3::Popup civ3::ui::popup_new() {
	const civ3::Popup popup = civ3::Popup(crt::operator_new(Popup::size).as<civ3::Popup>());
	if (!popup) return popup;
	return civ3::ui::popup_construct(popup);
}
// A click on the popup's region table (+0x1f1c): a link of detail 0 (not a
// dropdown's arrow) is chosen through the popup's slot 0xd4. The id and
// detail go to the argument slots, as the original's.
uint32_t civ3::ui::popup_click_region(Popup p, int32_t x, int32_t y) {
	civ3::storage_t<uint32_t> id_storage = static_cast<uint32_t>(x);
	civ3::storage_t<uint32_t> detail_storage = static_cast<uint32_t>(y);

	const Local<uint32_t> id = civ3::local_view<uint32_t>(id_storage);
	const Local<uint32_t> detail = civ3::local_view<uint32_t>(detail_storage);
	const int32_t position = region_map_at(p.table(), x, y, id.ptr(), detail.ptr());
	if (position == -1) return static_cast<uint32_t>(position);
	if (const uint32_t result = detail.get()) return result;
	return p.answer_region(id.get());
}
// ------------------------------------------------------------ answers

namespace {

constexpr uint32_t hidden_flag = 0x100, closes_flag = 0x4000, cancel_flag = 0x40;
constexpr uint32_t kind_check_box = 1, kind_none = 0xffffffff;

int32_t chosen(Popup popup) {
	if (popup.choices_storage().kind() == kind_check_box)
		return popup.choices_check_box().base().selected();
	return civ3::ui::list_box_selected_id(popup.choices_part());
}

void finish(Popup popup, bool redraw) {
	if (!(popup.flags() & hidden_flag)) {
		if (const civ3::Window owner = *popup.owner()) {
			owner.end_modal();
		} else {
			popup.form().window().end_modal();
			if (redraw) popup.refresh_answer();
		}
	}
}

} // namespace

// The answer of a button (its id: -2 Cancel, -1 OK, else a choice's): the
// result the selected choice, then the answer noted and the popup ended.
uint32_t civ3::ui::popup_answer(Popup popup, int32_t id) {
	popup.result() = 0;
	if (popup_choices_count(popup.choices_storage())) popup.result() = chosen(popup);
	if (id == -2) {
		if (popup.flags() & cancel_flag) popup.result() = -1;
		else {
			if (popup.choices_storage().kind() != kind_none) return 0u;
			popup.result() = 0;
		}
		popup.unknown_1fd8() = 0;
	} else {
		popup.unknown_1fd8() = id == -1 ? 0 : id;
	}
	finish(popup, false);
	if (popup.flags() & closes_flag) return popup.form().window().close();
	return 0u;
}
// Its vtable's query of the answer: 0 for a popup that closes on one, else
// 1 with the result the selected choice (where it has choices).
uint32_t civ3::ui::popup_take_answer(Popup popup, uint32_t) {
	if (popup.flags() & closes_flag) return 0;
	popup.result() = 0;
	const uint32_t kind = popup.choices_storage().kind();
	if (kind == kind_none || !popup.choices_part().rows().count()) return 1;
	popup.result() = chosen(popup);
	return 1;
}
// The running popup's answer from outside it (a key's): its result, the
// answer 0, and its end; not for a check box's.
uint32_t civ3::ui::popup_answer_running() {
	const Popup popup(net::net_globals::popup_running().get().as<Popup>());
	if (!popup) return 0u;
	const uint32_t kind = popup.choices_storage().kind();
	const uint32_t flags = popup.flags();
	if (kind == kind_check_box) return 0u;
	if (kind != kind_none && popup.choices_part().rows().count()) popup.result() = chosen(popup);
	popup.unknown_1fd8() = 0;
	finish(popup, true);
	if (flags & closes_flag) return popup.form().window().close();
	return 0u;
}
// ------------------------------------------------------------ the picture

// The draw (the window's, `part`), then the popup's picture (+0x13d4)
// inside its border at its surface's top left, for the whole window (part
// 0 or -1).
uint32_t civ3::ui::popup_draw_picture(Popup popup, int32_t part) {
	const Form form = popup.form();
	engine::form_draw_frame_parts(form, part);
	const Window window = form.window();
	const Surface surface_address = *window.frame_surfaces()[0];
	if (!surface_address || (part != -1 && part != 0)) return 0u;
	if (!popup.picture()) return 0u;
	const Surface surface = surface_address;
	civ3::storage_t<UiRect> rect_storage{};
	const UiRect rect = civ3::local_view<UiRect>(rect_storage);
	if (const engine::WindowSurface jsurface = surface.jgl_surface()->as<engine::WindowSurface>()) jsurface.get_bounds(rect);
	const int32_t border = window.frame_margin();
	rect.left() += border;
	rect.top() += border;
	rect.right() -= border;
	rect.bottom() -= border;
	return engine::sprite_draw(Sprite(popup.picture()), surface, static_cast<uint32_t>(rect.left().get()), static_cast<uint32_t>(rect.top().get()), Palette::none());
}
