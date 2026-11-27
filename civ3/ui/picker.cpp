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
#include "civ3/engine/rectangle.h"
#include "civ3/engine/window_state.h"

namespace {

using namespace civ3;

using SpritePointers = Array<Ptr<Sprite>, 3>;
CIV3_GLOBAL(picker_field_defaults, picker_field_defaults, gaddr<Sprite>[3]);
CIV3_GLOBAL(picker_button_defaults, picker_button_defaults, gaddr<Sprite>[3]);
CIV3_GLOBAL(popup_fonts, popup_fonts, gaddr<DrawingFont>[4]);

// The three images of a picker field or button.
SpritePointers sprites_at(gaddr<gaddr<Sprite>> sprites) {
	return deref(sprites.as<gaddr<Sprite>[3]>());
}

NameList rows(Picker p) {
	return (p.flags() & Picker::with_popup ? p.popup().popup().choices_part() : p.drop().box().base()).rows();
}

void copy_sprites(SpritePointers to, SpritePointers from) {
	for (uint32_t k = 0; k < SpritePointers::count; ++k) to[k] = from[k].get();
}

void free_defaults(SpritePointers defaults) {
	for (uint32_t k = 0; k < SpritePointers::count; ++k)
		if (const Sprite sprite = *defaults[k]; sprite) {
			sprite.delete_vector(1);
			defaults[k] = nullptr;
		}
}

// These named layout fields are still exposed as dwords in other controls.
void set_vtable(Window window, Vtable table) { window.vtable() = table; }
void set_vtable(Surface surface, Vtable table) { surface.vtable() = table; }
void set_vtable(ListBox box, Vtable table) { box.vtable() = table; }
void set_vtable(ListBoxBase part, Vtable table) { part.vtable() = table; }
void set_vbtable(ListBox box, Vtable table) { box.vbtable() = table; }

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

PickerField field_destruct(PickerField f) {
	set_field_vtables(f);
	f.picker() = 0;
	civ3::engine::form_destruct(f.form());
	return f;
}

} // namespace

// Its popup's parent, which makes it show its choices in the popup.
civ3::gaddr<civ3::Window> civ3::ui::picker_set_parent(Picker picker, gaddr<Window> parent) {
	picker.flags() |= Picker::with_popup;
	picker.parent() = parent;
	return parent;
}
// Its field closed (the field's slot 8); the close's result.
uint32_t civ3::ui::picker_field_close(Picker p) {
	return p.field().form().window().close();
}
// Its field's cursor refreshed; the refresh's result.
uint32_t civ3::ui::picker_field_refresh(Picker p) {
	return engine::form_reset(p.field().form());
}
// Its field's width, its jgl surface's (slot 0xd8), or 0 without one.
uint32_t civ3::ui::picker_field_width(Picker picker) {
	const JglSurface graphics = drawing_surface(picker.field().form().surface());
	return graphics ? static_cast<uint32_t>(graphics.width()) : 0;
}
// Its choices closed: its popup or its drop list's form.
uint32_t civ3::ui::picker_close(const civ3::Picker p) {
	if (p.flags() & Picker::with_popup) p.popup().popup().form().window().close();
	else p.drop().box().window().as<::civ3::Window>().close();
	const uint8_t flags = p.flags() & static_cast<uint8_t>(~Picker::open);
	p.flags() = flags;
	// The original leaves the new flags in al.
	return flags;
}
// The id of the row its list's cursor is on, or 0 for an empty list.
int32_t civ3::ui::picker_chosen_id(Picker p) {
	const NameList list = rows(p);
	return list.first() ? list.at_cursor().id().get() : 0;
}
// The name of the row its list's cursor is on. With its popup, the
// cursor is first put back on the first row of its own id (the choices'
// list may have moved it). An empty list reads address 4, as the
// original's null item does; the game draws no picker without choices.
civ3::gaddr<const char> civ3::ui::picker_selected_text(const civ3::Picker p) {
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
	const NameItem item = list.first() ? list.current() : NameItem::none();
	return item.name().get().as<const char>();
}
// The name of the row of `id` in its list (snippet_picker_text, the
// text snippets' choice of a picker's), the list's cursor left on it; 0
// where no row has it. The cursor is left on the first row then, or past
// the last.
civ3::gaddr<const char> civ3::ui::snippet_picker_text(Picker picker, int32_t id) {
	const NameList list = rows(picker);
	if (!list.first()) return nullptr;
	list.index() = 0;
	list.cursor() = list.first().get();
	for (int32_t k = 0; k < list.count(); ++k) {
		const NameNode node = list.at_cursor();
		if (node.id() == id) return list.current().name().get().as<const char>();
		list.index() += 1;
		list.cursor() = node.next().get();
	}
	return nullptr;
}

// Its button shown and enabled, or hidden (its style's bit 8), and the
// picker's `enabled` set as `on`.
uint32_t civ3::ui::picker_enable(const civ3::Picker p, const uint8_t on) {
	const Window button = p.button().control().form().window();
	if (on) {
		button.style() &= ~0x8u;
		button.open(0);
	} else {
		button.style() |= 0x8u;
		button.close();
	}
	p.enabled() = on;
	return 0u;
}
gaddr<uint32_t> civ3::ui::combo_set_topbar(gaddr<gaddr<Sprite>> sprites) {
	const SpritePointers defaults = picker_field_defaults();
	copy_sprites(defaults, sprites_at(sprites));
	// The original returns the position after the three copied sprite pointers.
	return defaults[SpritePointers::count].ptr().as<uint32_t>();
}
uint32_t civ3::ui::combo_free_topbar() {
	free_defaults(picker_field_defaults());
	return 0u;
}
gaddr<uint32_t> civ3::ui::combo_set_buttons(gaddr<gaddr<Sprite>> sprites) {
	const SpritePointers defaults = picker_button_defaults();
	copy_sprites(defaults, sprites_at(sprites));
	// The original returns the position after the three copied sprite pointers.
	return defaults[SpritePointers::count].ptr().as<uint32_t>();
}
uint32_t civ3::ui::combo_free_buttons() {
	free_defaults(picker_button_defaults());
	return 0u;
}
// The field's constructor: the form's, then its vtables and fields.
civ3::PickerField civ3::ui::picker_field_construct(const civ3::PickerField f) {
	civ3::engine::form_construct(f.form());
	set_field_vtables(f);
	f.picker() = 0;
	clear_rect(f.text_area());
	return f;
}
// Its destructor: its vtables back, then the form's.
uint32_t civ3::ui::picker_field_destruct(const civ3::PickerField f) {
	field_destruct(f);
	return 0u;
}
// Its deleting destructor, through the form's vtable or (`this` its
// surface's part) through the surface's.
PickerField civ3::ui::picker_field_delete(PickerField field, uint32_t flags) {
	const PickerField f = field_destruct(field);
	if (flags & 1) crt::operator_delete(f.ptr());
	return f;
}
PickerField civ3::ui::picker_field_surface_delete(Surface surface, uint32_t flags) {
	const PickerField f = field_destruct(Form::from_surface(surface).as<PickerField>());
	if (flags & 1) crt::operator_delete(f.ptr());
	return f;
}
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
	form.vtordisp() = static_cast<int32_t>(civ3::bytes_of(form) - civ3::bytes_of(drop.fixed_form()));
	part.vtordisp() = static_cast<int32_t>(civ3::bytes_of(part) - civ3::bytes_of(drop.fixed_part()));
}

} // namespace

civ3::Picker civ3::ui::picker_construct(const civ3::Picker p) {
	const PickerPopup popup = p.popup();
	const PickerDropList drop = p.drop();
	popup_construct(popup.popup());
	set_vtable(popup.popup().form().window(), CIV3_VTABLE(picker_popup_vtable));
	set_vtable(popup.popup().form().surface(), CIV3_VTABLE(picker_popup_surface_vtable));
	popup.picker() = 0;
	civ3::ui::picker_field_construct(p.field());
	civ3::ui::button_construct(p.button());
	set_vbtable(drop.box(), CIV3_VTABLE(drop_list_vbtable));
	engine::form_construct(drop.fixed_form());
	list_part_construct(drop.fixed_part());
	list_box_construct(drop.box(), 0);
	drop_list_vtables(drop);
	drop.picker() = 0;
	p.vtable() = CIV3_VTABLE(engine_picker_vtable);
	p.enabled() = 1;
	p.flags() = 0;
	for (uint32_t k = 0; k < 3; ++k) p.field_sprites()[k] = 0;
	for (uint32_t k = 0; k < 3; ++k) p.button_sprites()[k] = 0;
	p.field().picker() = p;
	drop.picker() = p;
	popup.picker() = p;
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
namespace {

Surface field_surface(Picker p) { return p.field().form().surface(); }
int32_t surface_width(Surface surface) {
	const JglSurface jgl = drawing_surface(surface);
	return jgl ? jgl.width() : 0;
}
int32_t surface_height(Surface surface) {
	const JglSurface jgl = drawing_surface(surface);
	return jgl ? jgl.height() : 0;
}

void style_field(Picker p) {
	engine::surface_set_style0(field_surface(p), 0x8000001f, 0xffffffffu, 2, 2);
	engine::surface_set_font(field_surface(p), *popup_fonts()[3], DrawingFont::none(), DrawingFont::none(), DrawingFont::none());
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
uint32_t destruct_picker_popup(PickerPopup self) {
	using namespace civ3::ui;
	self.picker() = 0;
	const Popup popup = self.popup();
	const Form form = popup.form();
	set_vtable(form.window(), CIV3_VTABLE(popup_base_vtable));
	set_vtable(form.surface(), CIV3_VTABLE(popup_part_base_vtable));
	popup_reset(popup);
	table_destruct(popup.table());
	// Destroy the concrete bases constructed with the embedded choices.
	const PopupChoicesStorage choices = popup.choices_storage();
	const Form choices_form = choices.form();
	popup_choices_destruct_members(choices_form);
	list_part_destruct(choices.part());
	engine::form_destruct(choices_form);
	constexpr auto how = whole ? Inline::whole : Inline::once;
	destruct_popup_list<how>(popup.texts());
	destruct_popup_list<how>(popup.script_button_labels());
	const Sprite sprite = popup.picture_sprite();
	sprite.vtable() = CIV3_VTABLE(sprite_vtable);
	engine::sprite_release(sprite);
	destruct_popup_button<Inline::once>(popup.cancel_button());
	destruct_popup_button<Inline::once>(popup.ok_button());
	engine::arena_destruct(popup.choices_arena());
	return engine::form_destruct(form);
}

} // namespace

// Its draw (0x00621050): its chosen id from its list's cursor, its field's
// sprites, then its current choice's name in the field (at (4, 4) where
// centred, else in the field's area less the button's width), and the field
// blitted.
uint32_t civ3::ui::picker_draw(const civ3::Picker p) {
	const gaddr<const char> text = picker_selected_text(p);
	p.chosen() = picker_chosen_id(p);
	civ3::ui::picker_draw_field(p);
	if (p.flags() & Picker::draws_background) style_field(p);
	const civ3::Window field = p.field().form().window();
	const int32_t left = field.area_left(), top = field.area_top();
	const int32_t right = field.area_right(), bottom = field.area_bottom();
	// The button's jgl surface's rectangle (its slot 0xd4); without a
	// surface the original reads address 0.
	const JglSurface jgl = drawing_surface(p.button().control().form().surface());
	const Clip rect = jgl ? jgl.bounds() : Clip(0);
	const int32_t end = right + rect.left() - rect.right();
	if (text) {
		const int32_t length = static_cast<int32_t>(Bytes(text).str().size());
		if (p.flags() & Picker::centred)
			engine::surface_draw_text(field_surface(p), text, 4, 4, length);
		else
			engine::surface_draw_text_in(field_surface(p), text, 0, 0, static_cast<uint32_t>(end - left), static_cast<uint32_t>(bottom - top), length);
	}
	engine::window_blit(p.field().form());
	return 0u;
}
// Its reset (0x00621010): drawn, its field opened, and its button where it
// is enabled. No caller reads what it leaves in eax.
void civ3::ui::picker_reset(const civ3::Picker p) {
	civ3::ui::picker_draw(p);
	p.field().as<::civ3::Window>().open(0);
	if (p.enabled()) p.button().as<::civ3::Window>().open(0);
	return;
}
// Its field's sprites drawn (0x006217f0): the defaults where it has none,
// the left end at 0, the middle tiled where the field is wider than the
// two ends, and the right end at the field's right.
uint32_t civ3::ui::picker_draw_field(const civ3::Picker p) {
	if (!p.field_sprites()[0]) copy_sprites(p.field_sprites(), picker_field_defaults());
	const Surface surface = field_surface(p);
	const Palette palette(0);
	engine::sprite_draw(Sprite(p.field_sprites()[0]), surface, 0, 0, palette);
	const int32_t ends = Sprite(p.field_sprites()[2]).width() + Sprite(p.field_sprites()[0]).width();
	if (surface_width(surface) > ends) {
		const Sprite middle(p.field_sprites()[1]);
		const int32_t height = middle.height();
		const int32_t width = surface_width(surface);
		engine::surface_tile_sprite(surface, middle, 0, 0, 2, 0, static_cast<uint32_t>(width - 4), static_cast<uint32_t>(height));
	}
	const int32_t width = surface_width(surface);
	const Sprite right(p.field_sprites()[2]);
	return engine::sprite_draw(right, surface, static_cast<uint32_t>(width - right.width()), 0, palette);
}
// Its field's sprites set (0x00621790) from `sprites`: the field resized
// (slot 0xc) to its width by the left end's height, then drawn.
uint32_t civ3::ui::picker_set_field_sprites(Picker p, gaddr<gaddr<Sprite>> sprites) {
	copy_sprites(p.field_sprites(), sprites_at(sprites));
	const int32_t height = Sprite(p.field_sprites()[0]).height();
	const int32_t width = surface_width(field_surface(p));
	p.field().form().window().resize(width, height, 0, 0);
	return picker_draw_field(p);
}
// Its button's sprites set (0x006218e0) from `sprites`: the button's
// images, the button moved to the field's right end, centred on its
// height, and drawn (slot 0x124) where the picker is enabled.
uint32_t civ3::ui::picker_set_button_sprites(Picker p, gaddr<gaddr<Sprite>> sprites) {
	copy_sprites(p.button_sprites(), sprites_at(sprites));
	const Button button = p.button();
	copy_sprites(button.images(), p.button_sprites());
	const int32_t height = surface_height(field_surface(p));
	const Sprite first(p.button_sprites()[0]);
	const int32_t button_height = first.height();
	const int32_t width = surface_width(field_surface(p));
	const Window window = button.control().form().window();
	const uint32_t result = engine::window_move(window, static_cast<uint32_t>(width - first.width() - 4), static_cast<uint32_t>((height - button_height) / 2));
	if (!p.enabled()) return result;
	window.refresh();
	return 0u;
}
// Its choices placed (0x00621170, `width` and `height` the button's and the
// drop list's height its creation gave): its popup under the field, on the
// screen, its right edge at the field's, or its drop list's form there, its
// list part's size, colours, border and font, and the picker drawn. 0.
uint32_t civ3::ui::picker_place(Picker p, uint32_t width, uint32_t height) {
	const Window field = p.field().form().window();
	// The caller passes the point at -4 and -8 through window_to_screen.

	civ3::storage_t<int32_t> bottom_storage{};
	civ3::storage_t<int32_t> left_storage{};
	const Local<int32_t> left = civ3::local_view<int32_t>(left_storage), bottom = civ3::local_view<int32_t>(bottom_storage);
	left.set(field.area_left());
	bottom.set(field.area_bottom());
	if (p.flags() & Picker::with_popup) {
		engine::window_to_screen(Window(p.window()), left.ptr(), bottom.ptr());
		const int32_t x = left.get(), y = bottom.get();
		if (p.flags() & Picker::with_popup) {
			const int32_t right = x + surface_width(field_surface(p));
			const Popup popup = p.popup().popup();
			const ListBoxBase part = popup.choices_part();
			const int32_t own = part.window_width();
			const int32_t width = own ? own : part.width().get();
			popup_set_position(popup, right - width, y);
			picker_draw(p);
			return 0;
		}
	}
	const ListBox drop = p.drop().box();
	const Window window = drop.window().window();
	const int32_t below = p.drop_offset();
	engine::window_move(window, static_cast<uint32_t>(left.get()), static_cast<uint32_t>(bottom.get() + below));
	window.resize(static_cast<int32_t>(width), static_cast<int32_t>(height - below), 0, 0);
	const ListBoxBase part = drop.base();
	part.width() = picker_field_width(p);
	part.height() = window.area_bottom() - window.area_top();
	part.flags() |= 3;
	part.gap() = 0;
	drop.unknown_40() = 0;
	drop.unknown_3c() = static_cast<int32_t>(0x80006e31u);
	drop.unknown_38() = static_cast<int32_t>(0x80006e31u);
	drop.unknown_18() = static_cast<int32_t>(0x8000011fu);
	engine::window_set_border(window, 0);
	window.background_sprite() = 0;
	window.background_color() = 0x80000200;
	drop.row_color() = 0x80007fd1;
	window.frame_dark() = 0x80000200;
	window.frame_light() = 0x80000200;
	part.attach_to(*p.window(), p.origin_x(), field.area_bottom(), 0);
	if (const DrawingFont font(p.list_font().get()); font)
		list_part_set_fonts(part, font, civ3::DrawingFont::none(), civ3::DrawingFont::none());
	list_box_refresh(drop);
	picker_draw(p);
	return 0;
}
// Its open (slot 0 of its vtable, 0x00621550): with its popup, its choice
// selected, its choices placed and the popup shown with the button its
// focus; else its drop list's form given its parent's focus (slot 0x130)
// and opened. Its flags get `open`; the drop list's path leaves them in al.
uint32_t civ3::ui::picker_open(const civ3::Picker p) {
	if (p.flags() & Picker::with_popup) {
		picker_select(p, p.chosen());
		picker_place(p, static_cast<uint32_t>(p.button_width()), static_cast<uint32_t>(p.list_height()));
		const Popup popup = p.popup().popup();
		popup.flags() |= 0x2210000;
		civ3::engine::window_system().modal_other().set(p.button().as<Window>());
		p.flags() |= Picker::open;
		return static_cast<uint32_t>(popup_show(popup, 0, 0));
	}
	const Window window = p.drop().box().window().window();
	window.parent()->window().focus(window);
	const uint32_t result = window.open(0);
	const uint8_t flags = p.flags() | Picker::open;
	p.flags() = flags;
	return (result & ~0xffu) | flags;
}
// The open of the pickers that put it first in their vtables (0x0047d760):
// the replay screen's (replay_picker_vtable), picker_vtable's of the city's
// production done and the research's choice, and that at 0x00666e50: the
// click's sound, then the picker's own open.
uint32_t civ3::ui::picker_open_with_sound(const civ3::Picker self) {
	game::play_sound_effect(0x27);
	return civ3::ui::picker_open(self);
}
// The choice of `id` (0x00621610), -1 none: the cursor of its list put on
// it where its field is shown, and the picker drawn.
uint32_t civ3::ui::picker_select(const civ3::Picker p, const int32_t id) {
	if (id == -1) return 0u;
	p.chosen() = id;
	const uint32_t shown = engine::window_shown(p.field().form().window());
	if (!shown) return shown;
	seek(rows(p), id);
	return civ3::ui::picker_draw(p);
}
// A choice added (0x00621c50): to its popup's choices, which are first
// emptied where its popup has no choices yet (flag 2); or to its drop list,
// emptied first and given no allocation where it has no rows.
int32_t civ3::ui::picker_add(Picker p, gaddr<const char> text, int32_t id) {
	if (p.flags() & Picker::with_popup) {
		const Popup popup = p.popup().popup();
		if (!(popup.flags() & 2)) popup_clear_choices(popup, 2, 0);
		return popup_add_choice(popup.choices(), text, id);
	}
	const ListBox drop = p.drop().box();
	if (!drop.base().rows().count()) {
		list_box_clear(drop);
		list_part_set_allocation(drop.base(), 0);
	}
	return list_box_add(drop, text, id, 0);
}
// Its creation (0x00620c80): at (x, y), `width` wide and as high as its
// field's left sprite, in `parent`, with its flags (1 draws_background, 2
// with_popup, 4 centred): its field's window, style and sprites, its
// button's sprites (the defaults', or a 25 by 25 button without), its
// button made at the field's right end and closed, its choices placed, and
// its drop list's colours and border. 7 where it has no field sprite at
// all, the field's window's error, or the place's result.
uint32_t civ3::ui::picker_create(Picker p, int32_t x, int32_t y, int32_t width, uint32_t height, Window parent, uint32_t how) {
	uint8_t flags = p.flags();
	flags = (how & 1) ? flags | Picker::draws_background : flags & ~Picker::draws_background;
	flags = (how & 2) ? flags | Picker::with_popup : flags & ~Picker::with_popup;
	if (how & 4) flags |= Picker::centred;
	p.flags() = flags;
	const SpritePointers defaults = picker_field_defaults();
	const gaddr<Sprite> default_sprite = defaults[0];
	const Sprite first(default_sprite ? default_sprite : p.field_sprites()[0].get());
	if (!first) return 7;
	// window_set_rect may update the rectangle before this code reads it again.
	civ3::storage_t<UiRect> rect_storage{};
	const UiRect rect = civ3::local_view<UiRect>(rect_storage);
	rect.left() = x;
	rect.top() = y;
	rect.right() = x + width;
	rect.bottom() = y + first.height();
	if (const uint32_t error = engine::window_set_rect(p.field().form(), rect, nullptr, 0xa0, parent, Window::none(), engine::WindowFrameMetrics::none()))
		return error;
	if (p.flags() & Picker::draws_background) style_field(p);
	if (defaults[0]) picker_set_field_sprites(p, defaults.ptr());

	const Button button = p.button();
	const SpritePointers button_defaults = picker_button_defaults();
	const SpritePointers from = p.button_sprites()[0] ? p.button_sprites() : button_defaults;
	int32_t button_width = 25, button_height = 25;
	if (const Sprite sprite = *from[0]; sprite) {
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
	const int32_t bx = surface_width(field_surface(p)) - button_width + 5;
	const int32_t by = (surface_height(field_surface(p)) - button_height) / 2;
	button_create(button, nullptr, 1, bx, by, button_width + 5, button_height, p.field().ptr(), 0);
	if (p.button_sprites()[0]) {
		picker_set_button_sprites(p, p.button_sprites().ptr());
	} else if (button_defaults[0]) {
		copy_sprites(button.images(), button_defaults);
		picker_set_button_sprites(p, button_defaults.ptr());
	}
	button.control().form().window().close();
	p.origin_x() = x;
	p.origin_y() = y;
	p.drop_offset() = button_height;
	p.button_width() = button_width;
	p.list_height() = static_cast<int32_t>(height);
	p.window() = parent;
	const uint32_t result = picker_place(p, static_cast<uint32_t>(button_width), height);
	if (p.flags() & Picker::with_popup) ListBox(p.popup().popup().choices().as<ListBox>()).look() |= 1;
	const ListBox drop = p.drop().box();
	drop.unknown_40() = 1;
	drop.unknown_3c() = static_cast<int32_t>(0x800056b2u);
	drop.unknown_38() = static_cast<int32_t>(0x800056b2u);
	drop.unknown_18() = static_cast<int32_t>(0x800000c5u);
	const Window window = drop.window().window();
	engine::window_set_border(window, 1);
	window.background_sprite() = 0;
	drop.row_color() = 0x80007eed;
	drop.look() |= 1;
	return result;
}
// Its field's slot 0xd4 (0x00621db0), its button's press: the button's
// state at 0x614 cleared and drawn (slot 0x124), then its choices closed
// where they are open, else opened (the picker's slot 0). 0 without a
// picker.
uint32_t civ3::ui::picker_field_toggle(const civ3::PickerField f, uint32_t) {
	const Picker owner = *f.picker();
	if (!owner) return 0;
	const Picker p = owner;
	p.button().control().pressed() = 0;
	p.button().control().form().window().refresh();
	if (p.flags() & Picker::open) return civ3::ui::picker_close(p);
	return p.open_choices();
}
// Its field's press (slot 0x74, 0x00621e00) at (x, y): where the picker
// draws its background, its slot 4 with its choice where the point is in
// the field's own area (0 otherwise); else the field's slot 0xd4 with 1.
// 0 without a picker.
uint32_t civ3::ui::picker_field_press(PickerField f, int32_t x, int32_t y) {
	const Picker p(f.picker());
	if (!p) return 0;
	if (!(p.flags() & Picker::draws_background)) return f.toggle(1);
	const UiRect area = f.text_area();
	if (!platform::rect::contains(civ3::rect_storage(area), x, y)) return 0;
	return p.show_choice_help(p.chosen());
}
// Its field's pointer's move (slot 0x68, 0x00621e60): where the picker
// draws its background, the arrow cursor (0x7f89) set unless it already
// has it with nothing else held (+0x208, +0x214). The original leaves the
// picker in eax where it does not, and 0 where the cursor is kept.
civ3::Word civ3::ui::picker_field_mouse_move(const civ3::PickerField f, uint32_t, uint32_t, uint32_t) {
	const Picker owner = *f.picker();
	if (!(owner.flags() & Picker::draws_background)) return owner;
	const Window window = f.form().window();
	if (!window.cursor_214().get() && !window.cursor_image() && window.system_cursor() == 0x7f89) return 0;
	return engine::window_set_cursor(window, 0x7f89);
}
namespace {

// The popup's and the drop list's slot 0x74, a choice made: the picker
// drawn and its slot 8, then its choices closed (the original reads the
// picker unchecked for the close).
uint32_t chosen(civ3::Picker owner) {
	if (owner) {
		civ3::ui::picker_draw(owner);
		owner.choice_changed();
	}
	return civ3::ui::picker_close(owner);
}

} // namespace

// The popup's (0x00621f40, `this` the popup) and the drop list's form's
// (0x00621f10, `this` the form, its picker 8 below; its vtable's thunk
// 0x006222b0 takes the vtordisp before the form off first).
uint32_t civ3::ui::picker_popup_chosen(Popup popup, int32_t, int32_t) {
	return chosen(*popup.as<PickerPopup>().picker());
}
uint32_t civ3::ui::drop_list_form_chosen(Form form, int32_t, int32_t) {
	return chosen(*PickerDropList::from_form(form).picker());
}
uint32_t civ3::ui::drop_list_slot_74(Form form, int32_t x, int32_t y) {
	return drop_list_form_chosen(form.adjusted_this(), x, y);
}
// Its popup's destructor (0x00622010), and its deleting destructors
// through the form's vtable (0x006221d0) and the surface's (0x006221f0,
// `this` the surface part).
uint32_t civ3::ui::picker_popup_destruct(Popup popup) {
	return destruct_picker_popup<true>(popup.as<PickerPopup>());
}
civ3::Popup civ3::ui::picker_popup_delete(Popup self, uint32_t flags) {
	const Popup popup = self;
	picker_popup_destruct(self);
	if (flags & 1) civ3::crt::operator_delete(popup.ptr());
	return popup;
}
civ3::Popup civ3::ui::picker_popup_surface_delete(Surface surface, uint32_t flags) {
	const Popup popup = Form::from_surface(surface).as<Popup>();
	picker_popup_destruct(popup);
	if (flags & 1) civ3::crt::operator_delete(popup.ptr());
	return popup;
}
// Its destructor (0x00620a30): its field's cursor refreshed and its drop
// list emptied, then its members' destructors in the reverse of their
// construction, the drop list's, the button's and the popup's inlined.
uint32_t civ3::ui::picker_destruct(const civ3::Picker p) {
	p.vtable() = CIV3_VTABLE(engine_picker_vtable);
	engine::form_reset(p.field().form());
	const PickerDropList drop = p.drop();
	const Form form = drop.fixed_form();
	list_box_clear(drop.box());
	drop_list_vtables(drop);
	drop.picker() = 0;
	list_box_destruct(drop.box().standalone_form());
	list_part_destruct(drop.fixed_part());
	engine::form_destruct(form);
	destruct_popup_button<Inline::once>(p.button());
	picker_field_destruct(p.field());
	return destruct_picker_popup<false>(p.popup());
}
// The picker base's default slots after its destructor: a choice opens its
// entry's page of the Civilopedia, and a hover plays the click.
uint32_t civ3::ui::picker_show_civilopedia(Picker, int32_t id) {
	return (civ3::ui::civilopedia_show_entry(civ3::the_civilopedia(), id, 1), 0u);
}
void civ3::ui::picker_click_sound(uint32_t) {
	game::play_sound_effect(0xf);
	return;
}
