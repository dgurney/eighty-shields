// The picker's small methods (civ3/include/civ3/ui/picker.h): its parent,
// its field's and button's show and hide, the id of its current choice, its
// close, the default sprites of every picker's field and button, and its
// field's constructor and destructors.
#include "civ3/ui/native/picker.h"
#include "civ3/crt/runtime.h"
#include "civ3/engine/native/drawing.h"
#include "civ3/engine/native/form.h"
#include "civ3/engine/native/sprites.h"
#include "civ3/engine/native/surface_tiles.h"
#include "civ3/engine/native/text_alignment.h"
#include "civ3/engine/native/text_flow.h"
#include "civ3/engine/native/window_create.h"
#include "civ3/engine/native/window_helpers.h"
#include "civ3/engine/native/window_manager.h"
#include "civ3/engine/native/window_redraw.h"
#include "civ3/game/audio.h"
#include "civ3/guest/bytes.h"
#include "civ3/guest/frame.h"
#include "civ3/ui/civilopedia.h"
#include "civ3/ui/game_popup.h"
#include "civ3/ui/list_part.h"
#include "civ3/ui/native/popup_choices_life.h"
#include "civ3/ui/native/popup_setters.h"
#include "platform/guest_rect.h"

namespace {

using namespace civ3;

struct PickerModalDefaultsLayout {
	[[maybe_unused]] static constexpr bool partial = true;
	uint8_t before_other[ui::window_state::modal_other];
	gaddr<Window> other;
};
struct PickerModalDefaults : View<PickerModalDefaults, PickerModalDefaultsLayout> {
	using View::View;
	CIV3_FIELDS(other)
};
CIV3_GLOBAL(picker_modal_defaults, ui_defaults, PickerModalDefaults);

using SpritePointers = Array<Field<uint32_t>, 3>;
CIV3_GLOBAL(picker_field_defaults, picker_field_defaults, uint32_t[3]);
CIV3_GLOBAL(picker_button_defaults, picker_button_defaults, uint32_t[3]);
CIV3_GLOBAL(popup_fonts, popup_fonts, uint32_t[4]);

NameList rows(Picker p) {
	return (p.flags() & Picker::with_popup ? p.popup().popup().choices_part() : p.drop().box().base()).rows();
}

void copy_sprites(SpritePointers to, SpritePointers from) {
	for (uint32_t k = 0; k < SpritePointers::count; ++k) to[k] = from[k].get();
}

void free_defaults(rc::Cpu& c, SpritePointers defaults) {
	for (uint32_t k = 0; k < SpritePointers::count; ++k)
		if (const Sprite sprite(c, defaults[k]); sprite) {
			sprite.delete_vector(c, 1);
			defaults[k] = 0;
		}
}

// These named layout fields are still exposed as dwords in other controls.
void set_vtable(Window window, Vtable table) { VptrField(window.mem, window.vtable().addr) = table; }
void set_vtable(Surface surface, Vtable table) { VptrField(surface.mem, surface.vtable().addr) = table; }
void set_vtable(ListBox box, Vtable table) { VptrField(box.mem, box.vtable().addr) = table; }
void set_vtable(ListBoxBase part, Vtable table) { VptrField(part.mem, part.vtable().addr) = table; }
void set_vbtable(ListBox box, Vtable table) { VptrField(box.mem, box.vbtable().addr) = table; }

void set_field_vtables(PickerField field) {
	set_vtable(field.form().window(), CIV3_VTABLE(picker_field_vtable));
	set_vtable(field.form().surface(), CIV3_VTABLE(picker_field_surface_vtable));
}

void clear_rect(UiRect rect) {
	rect.left() = 0;
	rect.top() = 0;
	rect.right() = 0;
	rect.bottom() = 0;
}

PickerField field_destruct(rc::Cpu& c, PickerField f) {
	set_field_vtables(f);
	f.picker() = 0;
	civ3::direct<civ3::engine::form_destruct>(c, f.form());
	return f;
}

} // namespace

// Its popup's parent, which makes it show its choices in the popup.
civ3::gaddr<civ3::Window> civ3::ui::picker_set_parent(rc::Cpu&, Picker picker, gaddr<Window> parent) {
	picker.flags() |= Picker::with_popup;
	picker.parent() = parent.addr;
	return parent;
}
CIV3_ADAPTER(picker_set_parent, civ3::ui::picker_set_parent);

// Its field closed (the field's slot 8); the close's result.
uint32_t civ3::ui::picker_field_close(rc::Cpu& c, Picker p) {
	return p.field().form().window().close(c);
}
CIV3_ADAPTER(picker_field_close, civ3::ui::picker_field_close);

// Its field's cursor refreshed; the refresh's result.
uint32_t civ3::ui::picker_field_refresh(rc::Cpu& c, Picker p) {
	return direct<engine::form_reset>(c, p.field().form());
}
CIV3_ADAPTER(picker_field_refresh, civ3::ui::picker_field_refresh);

// Its field's width, its jgl surface's (slot 0xd8), or 0 without one.
uint32_t civ3::ui::picker_field_width(rc::Cpu& c, Picker picker) {
	const JglSurface graphics = drawing_surface(c, picker.field().form().surface());
	return graphics ? static_cast<uint32_t>(graphics.width(c)) : 0;
}
CIV3_ADAPTER(picker_field_width, civ3::ui::picker_field_width);

// Its choices closed: its popup or its drop list's form.
uint32_t civ3::ui::picker_close(rc::Cpu& c, const civ3::Picker p) {
	if (p.flags() & Picker::with_popup) p.popup().popup().form().window().close(c);
	else ::civ3::Window(c, p.drop().box().window().addr).close(c);
	const uint8_t flags = p.flags() & static_cast<uint8_t>(~Picker::open);
	p.flags() = flags;
	// The original leaves the new flags in al.
	return (previous_result(c) & ~0xffu) | flags;
}
CIV3_ADAPTER(picker_close, civ3::ui::picker_close);

// The id of the row its list's cursor is on, or 0 for an empty list.
int32_t civ3::ui::picker_chosen_id(rc::Cpu&, Picker p) {
	const NameList list = rows(p);
	return list.first() ? list.at_cursor().id().get() : 0;
}
CIV3_ADAPTER(picker_chosen_id, civ3::ui::picker_chosen_id);

// The name of the row its list's cursor is on. With its popup, the
// cursor is first put back on the first row of its own id (the choices'
// list may have moved it). An empty list reads address 4, as the
// original's null item does; the game draws no picker without choices.
uint32_t civ3::ui::picker_selected_text(rc::Cpu& c, const civ3::Picker p) {
	const civ3::NameList list = rows(p);
	if (p.flags() & Picker::with_popup) {
		const int32_t id = list.first() ? list.at_cursor().id().get() : 0;
		if (list.first()) {
			list.index() = 0;
			list.cursor() = list.first().get();
			for (int32_t k = 0; k < list.count() && list.at_cursor().id().get() != id; ++k) {
				list.index() += 1;
				list.cursor() = list.at_cursor().next().get();
			}
		}
	}
	const NameItem item = list.first() ? list.current() : NameItem(c, 0);
	return item.name().get();
}
CIV3_ADAPTER(picker_selected_text, civ3::ui::picker_selected_text);

// The name of the row of `id` in its list (snippet_picker_text, the
// text snippets' choice of a picker's), the list's cursor left on it; 0
// where no row has it. The cursor is left on the first row then, or past
// the last.
civ3::gaddr<const char> civ3::ui::snippet_picker_text(rc::Cpu&, Picker picker, int32_t id) {
	const NameList list = rows(picker);
	if (!list.first()) return 0;
	list.index() = 0;
	list.cursor() = list.first().get();
	for (int32_t k = 0; k < list.count(); ++k) {
		const NameNode node = list.at_cursor();
		if (node.id() == id) return list.current().name().get();
		list.index() += 1;
		list.cursor() = node.next().get();
	}
	return 0;
}

CIV3_ADAPTER(snippet_picker_text, civ3::ui::snippet_picker_text);

// Its button shown and enabled, or hidden (its style's bit 8), and the
// picker's `enabled` set as `on`.
uint32_t civ3::ui::picker_enable(rc::Cpu& c, const civ3::Picker p, const uint8_t on) {
	const Window button = p.button().control().form().window();
	if (on) {
		button.style() &= ~0x8u;
		::civ3::Window(c, button.addr).open(c, 0);
	} else {
		button.style() |= 0x8u;
		::civ3::Window(c, button.addr).close(c);
	}
	p.enabled() = on;
	return previous_result(c);
}
CIV3_ADAPTER(picker_enable, civ3::ui::picker_enable);

gaddr<uint32_t> civ3::ui::combo_set_topbar(rc::Cpu& c, gaddr<const uint32_t> sprites) {
	const SpritePointers defaults = picker_field_defaults(c);
	copy_sprites(defaults, SpritePointers(defaults.mem, sprites.addr));
	// The original returns the position after the three copied sprite pointers.
	return defaults[SpritePointers::count].addr;
}
CIV3_ADAPTER(combo_set_topbar, civ3::ui::combo_set_topbar);
uint32_t civ3::ui::combo_free_topbar(rc::Cpu& c) {
	free_defaults(c, picker_field_defaults(c));
	return previous_result(c);
}
CIV3_ADAPTER(combo_free_topbar, civ3::ui::combo_free_topbar);
gaddr<uint32_t> civ3::ui::combo_set_buttons(rc::Cpu& c, gaddr<const uint32_t> sprites) {
	const SpritePointers defaults = picker_button_defaults(c);
	copy_sprites(defaults, SpritePointers(defaults.mem, sprites.addr));
	// The original returns the position after the three copied sprite pointers.
	return defaults[SpritePointers::count].addr;
}
CIV3_ADAPTER(combo_set_buttons, civ3::ui::combo_set_buttons);
uint32_t civ3::ui::combo_free_buttons(rc::Cpu& c) {
	free_defaults(c, picker_button_defaults(c));
	return previous_result(c);
}
CIV3_ADAPTER(combo_free_buttons, civ3::ui::combo_free_buttons);

// The field's constructor: the form's, then its vtables and fields.
civ3::PickerField civ3::ui::picker_field_construct(rc::Cpu& c, const civ3::PickerField f) {
	civ3::direct<civ3::engine::form_construct>(c, f.form());
	set_field_vtables(f);
	f.picker() = 0;
	clear_rect(f.text_area());
	return f;
}
CIV3_ADAPTER(picker_field_construct, civ3::ui::picker_field_construct);

// Its destructor: its vtables back, then the form's.
uint32_t civ3::ui::picker_field_destruct(rc::Cpu& c, const civ3::PickerField f) {
	field_destruct(c, f);
	return previous_result(c);
}
CIV3_ADAPTER(picker_field_destruct, civ3::ui::picker_field_destruct);

// Its deleting destructor, through the form's vtable or (`this` its
// surface's part) through the surface's.
PickerField civ3::ui::picker_field_delete(rc::Cpu& c, PickerField field, uint32_t flags) {
	const PickerField f = field_destruct(c, field);
	if (flags & 1) direct<crt::operator_delete>(c, gaddr<void>(f.addr));
	return f;
}
CIV3_ADAPTER(picker_field_delete, civ3::ui::picker_field_delete);
PickerField civ3::ui::picker_field_surface_delete(rc::Cpu& c, Surface surface, uint32_t flags) {
	const PickerField f = field_destruct(c, PickerField(c, Form::from_surface(surface).addr));
	if (flags & 1) direct<crt::operator_delete>(c, gaddr<void>(f.addr));
	return f;
}
CIV3_ADAPTER(picker_field_surface_delete, civ3::ui::picker_field_surface_delete);

namespace {

// The two virtual bases are placed by the current vbtable.
void drop_list_vtables(PickerDropList drop) {
	const ListBox box = drop.box();
	const Form form = box.window();
	const ListBoxBase part = box.base();
	set_vtable(box, CIV3_VTABLE(drop_list_vtable));
	set_vtable(form.window(), CIV3_VTABLE(drop_list_form_vtable));
	set_vtable(form.surface(), CIV3_VTABLE(drop_list_surface_vtable));
	set_vtable(part, CIV3_VTABLE(drop_list_part_vtable));
	form.vtordisp() = static_cast<int32_t>(form.addr - drop.fixed_form().addr);
	part.vtordisp() = static_cast<int32_t>(part.addr - drop.fixed_part().addr);
}

} // namespace

civ3::Picker civ3::ui::picker_construct(rc::Cpu& c, const civ3::Picker p) {
	const PickerPopup popup = p.popup();
	const PickerDropList drop = p.drop();
	direct<popup_construct>(c, popup.popup());
	set_vtable(popup.popup().form().window(), CIV3_VTABLE(picker_popup_vtable));
	set_vtable(popup.popup().form().surface(), CIV3_VTABLE(picker_popup_surface_vtable));
	popup.picker() = 0;
	civ3::direct<civ3::ui::picker_field_construct>(c, civ3::PickerField(c, p.field().addr));
	civ3::direct<civ3::ui::button_construct>(c, p.button());
	set_vbtable(drop.box(), CIV3_VTABLE(drop_list_vbtable));
	direct<engine::form_construct>(c, drop.fixed_form());
	direct<list_part_construct>(c, drop.fixed_part());
	direct<list_box_construct>(c, drop.box(), 0);
	drop_list_vtables(drop);
	drop.picker() = 0;
	p.vtable() = CIV3_VTABLE(engine_picker_vtable);
	p.enabled() = 1;
	p.flags() = 0;
	for (uint32_t k = 0; k < 3; ++k) p.field_sprites()[k] = 0;
	for (uint32_t k = 0; k < 3; ++k) p.button_sprites()[k] = 0;
	p.field().picker() = p.addr;
	drop.picker() = p.addr;
	popup.picker() = p.addr;
	p.unknown_20() = 0;
	p.origin_x() = 0;
	p.origin_y() = 0;
	p.button_width() = 0;
	p.drop_offset() = 0;
	p.window() = 0;
	p.chosen() = -1;
	p.list_font() = nullptr;
	p.unknown_34b8() = 0;
	return p;
}
CIV3_ADAPTER(picker_construct, civ3::ui::picker_construct);

namespace {

Surface field_surface(Picker p) { return p.field().form().surface(); }
int32_t surface_width(rc::Cpu& c, Surface surface) {
	const JglSurface jgl = drawing_surface(c, surface);
	return jgl ? jgl.width(c) : 0;
}
int32_t surface_height(rc::Cpu& c, Surface surface) {
	const JglSurface jgl = drawing_surface(c, surface);
	return jgl ? jgl.height(c) : 0;
}

void style_field(rc::Cpu& c, Picker p, uint32_t depth = 0) {
	direct_at<engine::surface_set_style0>(c, depth, field_surface(p), 0x8000001f, 0xffffffffu, 2, 2);
	direct_at<engine::surface_set_font>(c, depth, field_surface(p),
		DrawingFont(c, popup_fonts(c)[3]), DrawingFont(c, 0), DrawingFont(c, 0), DrawingFont(c, 0));
}

// The cursor rests on the first row of the id, or past the last one.
void seek(NameList list, int32_t id) {
	if (!list.first()) return;
	list.index() = 0;
	list.cursor() = list.first().get();
	for (int32_t k = 0; k < list.count(); ++k) {
		const NameNode node = list.at_cursor();
		if (node.id() == id) return;
		list.index() += 1;
		list.cursor() = node.next().get();
	}
}

template <bool whole>
uint32_t destruct_picker_popup(rc::Cpu& c, PickerPopup self) {
	using namespace civ3::ui;
	self.picker() = 0;
	const Popup popup = self.popup();
	const Form form = popup.form();
	set_vtable(form.window(), CIV3_VTABLE(popup_base_vtable));
	set_vtable(form.surface(), CIV3_VTABLE(popup_part_base_vtable));
	direct<popup_reset>(c, popup);
	direct<table_destruct>(c, popup.table());
	// Destroy the concrete bases constructed with the embedded choices.
	const PopupChoicesStorage choices = popup.choices_storage();
	const Form choices_form = choices.form();
	direct<popup_choices_destruct_members>(c, choices_form);
	direct<list_part_destruct>(c, choices.part());
	direct<engine::form_destruct>(c, choices_form);
	constexpr auto how = whole ? Inline::whole : Inline::once;
	destruct_popup_list<how>(c, 0, popup.texts());
	destruct_popup_list<how>(c, 0, popup.script_button_labels());
	const Sprite sprite = popup.picture_sprite();
	sprite.vtable() = CIV3_VTABLE(sprite_vtable);
	direct<engine::sprite_release>(c, sprite);
	destruct_popup_button<Inline::once>(c, 0, popup.cancel_button());
	destruct_popup_button<Inline::once>(c, 0, popup.ok_button());
	direct<engine::arena_destruct>(c, popup.choices_arena());
	return direct<engine::form_destruct>(c, form);
}

} // namespace

// Its draw (0x00621050): its chosen id from its list's cursor, its field's
// sprites, then its current choice's name in the field (at (4, 4) where
// centred, else in the field's area less the button's width), and the field
// blitted.
uint32_t civ3::ui::picker_draw(rc::Cpu& c, const civ3::Picker p) {
	const gaddr<const char> text = direct<picker_selected_text>(c, p);
	p.chosen() = direct<picker_chosen_id>(c, p);
	civ3::direct<civ3::ui::picker_draw_field>(c, civ3::Picker(c, p.addr));
	if (p.flags() & Picker::draws_background) style_field(c, p);
	const civ3::Window field = p.field().form().window();
	const int32_t left = field.area_left(), top = field.area_top();
	const int32_t right = field.area_right(), bottom = field.area_bottom();
	// The button's jgl surface's rectangle (its slot 0xd4); without a
	// surface the original reads address 0.
	const JglSurface jgl = drawing_surface(c, p.button().control().form().surface());
	const Clip rect = jgl ? jgl.bounds(c) : Clip(c, 0);
	const int32_t end = right + rect.left() - rect.right();
	if (text.addr) {
		const int32_t length = static_cast<int32_t>(Bytes(c, text).str().size());
		if (p.flags() & Picker::centred)
			direct<engine::surface_draw_text>(c, field_surface(p), text, 4, 4, length);
		else
			direct<engine::surface_draw_text_in>(c, field_surface(p), text, 0, 0,
			                                    static_cast<uint32_t>(end - left), static_cast<uint32_t>(bottom - top), length);
	}
	direct<engine::window_blit>(c, p.field().form());
	return previous_result(c);
}
CIV3_ADAPTER(picker_draw, civ3::ui::picker_draw);

// Its reset (0x00621010): drawn, its field opened, and its button where it
// is enabled. No caller reads what it leaves in eax.
void civ3::ui::picker_reset(rc::Cpu& c, const civ3::Picker p) {
	civ3::direct<civ3::ui::picker_draw>(c, civ3::Picker(c, p.addr));
	::civ3::Window(c, p.field().addr).open(c, 0);
	if (p.enabled()) ::civ3::Window(c, p.button().addr).open(c, 0);
	return;
}
CIV3_ADAPTER(picker_reset, civ3::ui::picker_reset);

// Its field's sprites drawn (0x006217f0): the defaults where it has none,
// the left end at 0, the middle tiled where the field is wider than the
// two ends, and the right end at the field's right.
uint32_t civ3::ui::picker_draw_field(rc::Cpu& c, const civ3::Picker p) {
	if (!p.field_sprites()[0]) copy_sprites(p.field_sprites(), picker_field_defaults(c));
	const Surface surface = field_surface(p);
	const Palette palette(c, 0);
	direct<engine::sprite_draw>(c, Sprite(c, p.field_sprites()[0]), surface, 0, 0, palette);
	const int32_t ends = Sprite(c, p.field_sprites()[2]).width() + Sprite(c, p.field_sprites()[0]).width();
	if (surface_width(c, surface) > ends) {
		const Sprite middle(c, p.field_sprites()[1]);
		const int32_t height = middle.height();
		const int32_t width = surface_width(c, surface);
		direct<engine::surface_tile_sprite>(c, surface.addr, middle.addr, 0, 0, 2, 0,
		                                    static_cast<uint32_t>(width - 4), static_cast<uint32_t>(height));
	}
	const int32_t width = surface_width(c, surface);
	const Sprite right(c, p.field_sprites()[2]);
	return direct<engine::sprite_draw>(c, right, surface, static_cast<uint32_t>(width - right.width()), 0, palette);
}
CIV3_ADAPTER(picker_draw_field, civ3::ui::picker_draw_field);

// Its field's sprites set (0x00621790) from `sprites`: the field resized
// (slot 0xc) to its width by the left end's height, then drawn.
uint32_t civ3::ui::picker_set_field_sprites(rc::Cpu& c, Picker p, gaddr<const uint32_t> sprites) {
	copy_sprites(p.field_sprites(), SpritePointers(p.mem, sprites.addr));
	const int32_t height = Sprite(c, p.field_sprites()[0]).height();
	const int32_t width = surface_width(c, field_surface(p));
	p.field().form().window().resize(c, width, height, 0, 0);
	return direct<picker_draw_field>(c, p);
}
CIV3_ADAPTER(picker_set_field_sprites, civ3::ui::picker_set_field_sprites);

// Its button's sprites set (0x006218e0) from `sprites`: the button's
// images, the button moved to the field's right end, centred on its
// height, and drawn (slot 0x124) where the picker is enabled.
uint32_t civ3::ui::picker_set_button_sprites(rc::Cpu& c, Picker p, gaddr<const uint32_t> sprites) {
	copy_sprites(p.button_sprites(), SpritePointers(p.mem, sprites.addr));
	const Button button = p.button();
	copy_sprites(button.images(), p.button_sprites());
	const int32_t height = surface_height(c, field_surface(p));
	const Sprite first(c, p.button_sprites()[0]);
	const int32_t button_height = first.height();
	const int32_t width = surface_width(c, field_surface(p));
	const Window window = button.control().form().window();
	const uint32_t result = direct<engine::window_move>(c, window, static_cast<uint32_t>(width - first.width() - 4),
	                                                    static_cast<uint32_t>((height - button_height) / 2));
	if (!p.enabled()) return result;
	window.refresh(c);
	return previous_result(c);
}
CIV3_ADAPTER(picker_set_button_sprites, civ3::ui::picker_set_button_sprites);

// Its choices placed (0x00621170, `width` and `height` the button's and the
// drop list's height its creation gave): its popup under the field, on the
// screen, its right edge at the field's, or its drop list's form there, its
// list part's size, colours, border and font, and the picker drawn. 0.
uint32_t civ3::ui::picker_place(rc::Cpu& c, Picker p, uint32_t width, uint32_t height) {
	const Window field = p.field().form().window();
	// The caller passes the point at -4 and -8 through window_to_screen.
	const Frame frame(c);
	const Local<int32_t> left = frame.local<int32_t>(4), bottom = frame.local<int32_t>(8);
	left.set(field.area_left());
	bottom.set(field.area_bottom());
	if (p.flags() & Picker::with_popup) {
		direct_at<engine::window_to_screen>(c, 8, Window(c, p.window()), left.ptr(), bottom.ptr());
		const int32_t x = left.get(), y = bottom.get();
		if (p.flags() & Picker::with_popup) {
			const int32_t right = x + surface_width(c, field_surface(p));
			const Popup popup = p.popup().popup();
			const ListBoxBase part = popup.choices_part();
			const int32_t own = part.window_width();
			const int32_t width = own ? own : part.width().get();
			direct<popup_set_position>(c, popup, right - width, y);
			direct<picker_draw>(c, p);
			return 0;
		}
	}
	const ListBox drop = p.drop().box();
	const Window window = drop.window().window();
	const int32_t below = p.drop_offset();
	direct<engine::window_move>(c, window, static_cast<uint32_t>(left.get()), static_cast<uint32_t>(bottom.get() + below));
	window.resize(c, static_cast<int32_t>(width), static_cast<int32_t>(height - below), 0, 0);
	const ListBoxBase part = drop.base();
	part.width() = direct<picker_field_width>(c, p);
	part.height() = window.area_bottom() - window.area_top();
	part.flags() |= 3;
	part.gap() = 0;
	drop.unknown_40() = 0;
	drop.unknown_3c() = static_cast<int32_t>(0x80006e31u);
	drop.unknown_38() = static_cast<int32_t>(0x80006e31u);
	drop.unknown_18() = static_cast<int32_t>(0x8000011fu);
	direct<engine::window_set_border>(c, window, 0);
	window.background_sprite() = 0;
	window.background_color() = 0x80000200;
	drop.row_color() = 0x80007fd1;
	window.frame_dark() = 0x80000200;
	window.frame_light() = 0x80000200;
	part.attach_to_window(c, p.window(), p.origin_x(), field.area_bottom(), 0);
	if (const DrawingFont font(c, p.list_font().get()); font)
		direct<list_part_set_fonts>(c, part, font, 0, 0);
	direct<list_box_refresh>(c, drop);
	direct<picker_draw>(c, p);
	return 0;
}
CIV3_ADAPTER(picker_place, civ3::ui::picker_place);

// Its open (slot 0 of its vtable, 0x00621550): with its popup, its choice
// selected, its choices placed and the popup shown with the button its
// focus; else its drop list's form given its parent's focus (slot 0x130)
// and opened. Its flags get `open`; the drop list's path leaves them in al.
uint32_t civ3::ui::picker_open(rc::Cpu& c, const civ3::Picker p) {
	if (p.flags() & Picker::with_popup) {
		direct<picker_select>(c, p, p.chosen());
		direct<picker_place>(c, p, static_cast<uint32_t>(p.button_width()), static_cast<uint32_t>(p.list_height()));
		const Popup popup = p.popup().popup();
		popup.flags() |= 0x2210000;
		picker_modal_defaults(c).other().set(p.button().addr);
		p.flags() |= Picker::open;
		return static_cast<uint32_t>(direct<popup_show>(c, popup, 0, 0));
	}
	const Window window = p.drop().box().window().window();
	Window(c, window.parent()).focus(c, gaddr<Window>(window.addr));
	const uint32_t result = window.open(c, 0);
	const uint8_t flags = p.flags() | Picker::open;
	p.flags() = flags;
	return (result & ~0xffu) | flags;
}
CIV3_ADAPTER(picker_open, civ3::ui::picker_open);

// The open of the pickers that put it first in their vtables (0x0047d760):
// the replay screen's (replay_picker_vtable), picker_vtable's of the city's
// production done and the research's choice, and that at 0x00666e50: the
// click's sound, then the picker's own open.
uint32_t civ3::ui::picker_open_with_sound(rc::Cpu& c, const uint32_t self) {
	direct<game::play_sound_effect>(c, 0x27);
	return civ3::direct<civ3::ui::picker_open>(c, civ3::Picker(c, self));
}
CIV3_ADAPTER(picker_open_with_sound, civ3::ui::picker_open_with_sound);

// The choice of `id` (0x00621610), -1 none: the cursor of its list put on
// it where its field is shown, and the picker drawn.
uint32_t civ3::ui::picker_select(rc::Cpu& c, const civ3::Picker p, const int32_t id) {
	if (id == -1) return previous_result(c);
	p.chosen() = id;
	const uint32_t shown = direct<engine::window_shown>(c, p.field().form().window());
	if (!shown) return shown;
	seek(rows(p), id);
	return civ3::direct<civ3::ui::picker_draw>(c, civ3::Picker(c, p.addr));
}
CIV3_ADAPTER(picker_select, civ3::ui::picker_select);

// A choice added (0x00621c50): to its popup's choices, which are first
// emptied where its popup has no choices yet (flag 2); or to its drop list,
// emptied first and given no allocation where it has no rows.
int32_t civ3::ui::picker_add(rc::Cpu& c, Picker p, gaddr<const char> text, int32_t id) {
	if (p.flags() & Picker::with_popup) {
		const Popup popup = p.popup().popup();
		if (!(popup.flags() & 2)) direct<popup_clear_choices>(c, popup, 2, 0);
		return direct<popup_add_choice>(c, popup.choices(), text, id);
	}
	const ListBox drop = p.drop().box();
	if (!drop.base().rows().count()) {
		direct<list_box_clear>(c, drop);
		direct<list_part_set_allocation>(c, drop.base(), 0);
	}
	return direct<list_box_add>(c, drop, text, id, 0);
}
CIV3_ADAPTER(picker_add, civ3::ui::picker_add);

// Its creation (0x00620c80): at (x, y), `width` wide and as high as its
// field's left sprite, in `parent`, with its flags (1 draws_background, 2
// with_popup, 4 centred): its field's window, style and sprites, its
// button's sprites (the defaults', or a 25 by 25 button without), its
// button made at the field's right end and closed, its choices placed, and
// its drop list's colours and border. 7 where it has no field sprite at
// all, the field's window's error, or the place's result.
uint32_t civ3::ui::picker_create(rc::Cpu& c, Picker p, int32_t x, int32_t y, int32_t width,
                                 uint32_t height, Window parent, uint32_t how) {
	uint8_t flags = p.flags();
	flags = (how & 1) ? flags | Picker::draws_background : flags & ~Picker::draws_background;
	flags = (how & 2) ? flags | Picker::with_popup : flags & ~Picker::with_popup;
	if (how & 4) flags |= Picker::centred;
	p.flags() = flags;
	const SpritePointers defaults = picker_field_defaults(c);
	const uint32_t default_sprite = defaults[0];
	const Sprite first(c, default_sprite ? default_sprite : p.field_sprites()[0].get());
	if (!first) return 7;
	// window_set_rect may update the rectangle before this code reads it again.
	constexpr uint32_t depth = 0x20;
	const UiRect rect = Frame(c).local<UiRect>(depth);
	rect.left() = x;
	rect.top() = y;
	rect.right() = x + width;
	rect.bottom() = y + first.height();
	if (const uint32_t error = direct_at<engine::window_set_rect>(c, depth, p.field().form(), rect, gaddr<const char>(0),
	                                                              0xa0, parent, Window(c, 0), engine::WindowFrameMetrics(c, 0)))
		return error;
	if (p.flags() & Picker::draws_background) style_field(c, p, depth);
	if (defaults[0]) direct_at<picker_set_field_sprites>(c, depth, p, gaddr<const uint32_t>(defaults.addr));

	const Button button = p.button();
	const SpritePointers button_defaults = picker_button_defaults(c);
	const SpritePointers from = p.button_sprites()[0] ? p.button_sprites() : button_defaults;
	int32_t button_width = 25, button_height = 25;
	if (const Sprite sprite(c, from[0]); sprite) {
		button_height = sprite.height();
		button_width = sprite.trimmed_width();
		copy_sprites(button.images(), from);
	}
	if (p.flags() & Picker::draws_background) {
		const int32_t right = rect.right() - button_width - rect.left();
		const int32_t bottom = rect.bottom() - rect.top();
		const UiRect area = p.field().text_area();
		rect.left() = 0;
		area.left() = 0;
		rect.top() = 0;
		area.top() = 0;
		rect.right() = right;
		area.right() = right;
		rect.bottom() = bottom;
		area.bottom() = bottom;
	}
	const int32_t bx = surface_width(c, field_surface(p)) - button_width + 5;
	const int32_t by = (surface_height(c, field_surface(p)) - button_height) / 2;
	direct<button_create>(c, button, gaddr<const char>(0), 1, bx, by, button_width + 5, button_height,
	                      gaddr<void>(p.field().addr), 0);
	if (p.button_sprites()[0]) {
		direct<picker_set_button_sprites>(c, p, gaddr<const uint32_t>(p.button_sprites().addr));
	} else if (button_defaults[0]) {
		copy_sprites(button.images(), button_defaults);
		direct<picker_set_button_sprites>(c, p, gaddr<const uint32_t>(button_defaults.addr));
	}
	button.control().form().window().close(c);
	p.origin_x() = x;
	p.origin_y() = y;
	p.drop_offset() = button_height;
	p.button_width() = button_width;
	p.list_height() = static_cast<int32_t>(height);
	p.window() = parent.addr;
	const uint32_t result = direct<picker_place>(c, p, static_cast<uint32_t>(button_width), height);
	if (p.flags() & Picker::with_popup) ListBox(c, p.popup().popup().choices().addr).look() |= 1;
	const ListBox drop = p.drop().box();
	drop.unknown_40() = 1;
	drop.unknown_3c() = static_cast<int32_t>(0x800056b2u);
	drop.unknown_38() = static_cast<int32_t>(0x800056b2u);
	drop.unknown_18() = static_cast<int32_t>(0x800000c5u);
	const Window window = drop.window().window();
	direct<engine::window_set_border>(c, window, 1);
	window.background_sprite() = 0;
	drop.row_color() = 0x80007eed;
	drop.look() |= 1;
	return result;
}
CIV3_ADAPTER(picker_create, civ3::ui::picker_create);

// Its field's slot 0xd4 (0x00621db0), its button's press: the button's
// state at 0x614 cleared and drawn (slot 0x124), then its choices closed
// where they are open, else opened (the picker's slot 0). 0 without a
// picker.
uint32_t civ3::ui::picker_field_toggle(rc::Cpu& c, const civ3::PickerField f, uint32_t) {
	const uint32_t owner = f.picker();
	if (!owner) return 0;
	const Picker p(c, owner);
	p.button().control().pressed() = 0;
	p.button().control().form().window().refresh(c);
	if (p.flags() & Picker::open) return civ3::direct<civ3::ui::picker_close>(c, civ3::Picker(c, p.addr));
	return p.open_choices(c);
}
CIV3_ADAPTER(picker_field_toggle, civ3::ui::picker_field_toggle);

// Its field's press (slot 0x74, 0x00621e00) at (x, y): where the picker
// draws its background, its slot 4 with its choice where the point is in
// the field's own area (0 otherwise); else the field's slot 0xd4 with 1.
// 0 without a picker.
uint32_t civ3::ui::picker_field_press(rc::Cpu& c, PickerField f, int32_t x, int32_t y) {
	const Picker p(c, f.picker());
	if (!p) return 0;
	if (!(p.flags() & Picker::draws_background)) return f.toggle(c, 1);
	const UiRect area = f.text_area();
	if (!platform_at<platform::rect::contains>(c, 0, area.addr, x, y)) return 0;
	return p.show_choice_help(c, p.chosen());
}
CIV3_ADAPTER(picker_field_press, civ3::ui::picker_field_press);

// Its field's pointer's move (slot 0x68, 0x00621e60): where the picker
// draws its background, the arrow cursor (0x7f89) set unless it already
// has it with nothing else held (+0x208, +0x214). The original leaves the
// picker in eax where it does not, and 0 where the cursor is kept.
uint32_t civ3::ui::picker_field_mouse_move(rc::Cpu& c, const civ3::PickerField f, uint32_t, uint32_t, uint32_t) {
	const uint32_t owner = f.picker();
	if (!(Picker(c, owner).flags() & Picker::draws_background)) return owner;
	const Window window = f.form().window();
	if (!window.cursor_214() && !window.cursor_image() && window.system_cursor() == 0x7f89) return 0;
	return direct<engine::window_set_cursor>(c, window, 0x7f89);
}
CIV3_ADAPTER(picker_field_mouse_move, civ3::ui::picker_field_mouse_move);

namespace {

// The popup's and the drop list's slot 0x74, a choice made: the picker
// drawn and its slot 8, then its choices closed (the original reads the
// picker unchecked for the close).
uint32_t chosen(rc::Cpu& c, uint32_t owner) {
	if (owner) {
		civ3::direct<civ3::ui::picker_draw>(c, civ3::Picker(c, owner));
		Picker(c, owner).choice_changed(c);
	}
	return civ3::direct<civ3::ui::picker_close>(c, civ3::Picker(c, owner));
}

} // namespace

// The popup's (0x00621f40, `this` the popup) and the drop list's form's
// (0x00621f10, `this` the form, its picker 8 below; its vtable's thunk
// 0x006222b0 takes the vtordisp before the form off first).
uint32_t civ3::ui::picker_popup_chosen(rc::Cpu& c, Popup popup, int32_t, int32_t) {
	return chosen(c, PickerPopup(c, popup.addr).picker().get());
}
CIV3_ADAPTER(picker_popup_chosen, civ3::ui::picker_popup_chosen);
uint32_t civ3::ui::drop_list_form_chosen(rc::Cpu& c, Form form, int32_t, int32_t) {
	return chosen(c, PickerDropList::from_form(form).picker().get());
}
CIV3_ADAPTER(drop_list_form_chosen, civ3::ui::drop_list_form_chosen);
uint32_t civ3::ui::drop_list_slot_74(rc::Cpu& c, Form form, int32_t x, int32_t y) {
	return drop_list_form_chosen(c, form.adjusted_this(), x, y);
}
CIV3_ADAPTER(drop_list_slot_74, civ3::ui::drop_list_slot_74);

// Its popup's destructor (0x00622010), and its deleting destructors
// through the form's vtable (0x006221d0) and the surface's (0x006221f0,
// `this` the surface part).
uint32_t civ3::ui::picker_popup_destruct(rc::Cpu& c, Popup popup) {
	return destruct_picker_popup<true>(c, PickerPopup(c, popup.addr));
}
CIV3_ADAPTER(picker_popup_destruct, civ3::ui::picker_popup_destruct);
uint32_t civ3::ui::picker_popup_delete(rc::Cpu& c, Popup self, uint32_t flags) {
	const uint32_t popup = self.addr;
	direct<picker_popup_destruct>(c, self);
	if (flags & 1) civ3::direct<civ3::crt::operator_delete>(c, civ3::gaddr<void>(popup));
	return popup;
}
CIV3_ADAPTER(picker_popup_delete, civ3::ui::picker_popup_delete);
uint32_t civ3::ui::picker_popup_surface_delete(rc::Cpu& c, Surface surface, uint32_t flags) {
	const uint32_t popup = Form::from_surface(surface).addr;
	direct<picker_popup_destruct>(c, Popup(c, popup));
	if (flags & 1) civ3::direct<civ3::crt::operator_delete>(c, civ3::gaddr<void>(popup));
	return popup;
}
CIV3_ADAPTER(picker_popup_surface_delete, civ3::ui::picker_popup_surface_delete);

// Its destructor (0x00620a30): its field's cursor refreshed and its drop
// list emptied, then its members' destructors in the reverse of their
// construction, the drop list's, the button's and the popup's inlined.
uint32_t civ3::ui::picker_destruct(rc::Cpu& c, const civ3::Picker p) {
	p.vtable() = CIV3_VTABLE(engine_picker_vtable);
	direct<engine::form_reset>(c, p.field().form());
	const PickerDropList drop = p.drop();
	const Form form = drop.fixed_form();
	direct<list_box_clear>(c, drop.box());
	drop_list_vtables(drop);
	drop.picker() = 0;
	direct<list_box_destruct>(c, drop.box().standalone_form());
	direct<list_part_destruct>(c, drop.fixed_part());
	direct<engine::form_destruct>(c, form);
	destruct_popup_button<Inline::once>(c, 0, p.button());
	direct<picker_field_destruct>(c, p.field());
	return destruct_picker_popup<false>(c, p.popup());
}
CIV3_ADAPTER(picker_destruct, civ3::ui::picker_destruct);

// The picker base's default slots after its destructor: a choice opens its
// entry's page of the Civilopedia, and a hover plays the click.
uint32_t civ3::ui::picker_show_civilopedia(rc::Cpu& c, Picker, int32_t id) {
	return (civ3::direct<civ3::ui::civilopedia_show_entry>(c, civ3::the_civilopedia(c),
		id, 1), civ3::previous_result(c));
}
CIV3_ADAPTER(picker_show_civilopedia, civ3::ui::picker_show_civilopedia);
void civ3::ui::picker_click_sound(rc::Cpu& c, uint32_t) {
	direct<game::play_sound_effect>(c, 0xf);
	return;
}
CIV3_ADAPTER(picker_click_sound, civ3::ui::picker_click_sound);
