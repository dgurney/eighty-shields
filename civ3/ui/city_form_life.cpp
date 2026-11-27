// The city screen's life (civ3/include/civ3/ui/city_form.h): the global's
// static constructor and the destructor it gives atexit, the constructor
// and destructor of the form and its members, the deleting destructors of
// its classes, and the thunks of its vtables' slots.
//
// The constructor and the destructor keep the original's exception state
// out: guest exceptions are never dispatched (docs/ARCHITECTURE.md,
// "Exceptions"), so the unwind funclets that read it never run.

#include "platform/lifetime.h"
#include "civ3/guest/bytes.h"
#include "civ3/game/native/folded_methods.h"
#include "civ3/crt/host.h"
#include "civ3/engine/native/audio_helpers.h"
#include "civ3/engine/native/surface.h"
#include "civ3/ui/list_box.h"
#include "civ3/guest/code.h"
#include "civ3/ui/main_screen.h"
#include "civ3/engine/native/animation_ends.h"
#include "civ3/engine/native/button_reset.h"
#include "civ3/engine/native/form.h"
#include "civ3/engine/native/sprites.h"
#include "civ3/ui/native/button_input.h"
#include "civ3/ui/native/scroll_bar_input.h"
#include "civ3/net/multiplayer.h"
#include "civ3/ui/native/city_form_life.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/native/city_form_units.h"
#include "civ3/net/poll.h"
#include "civ3/crt/runtime.h"
#include "civ3/guest/override.h"
#include "civ3/ui/city_form.h"
#include "civ3/ui/list_part.h"

namespace civ3::ui {

namespace {

// The arrays of sprites in the form, as the constructor makes them and the
// destructor ends them, in the constructor's order.
struct SpriteArray {
	uint32_t at;
	int32_t count;
};
constexpr SpriteArray sprite_arrays[] = {
    {offsetof(CityFormLayout, hurry_pictures), 3},     {offsetof(CityFormLayout, governor_pictures), 3},
    {offsetof(CityFormLayout, draft_pictures), 3},     {offsetof(CityFormLayout, production_pictures), 3},
    {offsetof(CityFormLayout, icons), 25},             {offsetof(CityFormLayout, large_icons), 4},
    {offsetof(CityFormLayout, resources_pictures), 3}, {offsetof(CityFormLayout, previous_pictures), 12}};

// The sprites of their own after the arrays, in the constructor's order.
constexpr uint32_t bar_sprites[] = {offsetof(CityFormLayout, bottom_bar),  offsetof(CityFormLayout, bottom_alpha),
                                    offsetof(CityFormLayout, top_bar),     offsetof(CityFormLayout, top_alpha),
                                    offsetof(CityFormLayout, queue_box),   offsetof(CityFormLayout, queue_bar),
                                    offsetof(CityFormLayout, sprite_6664), offsetof(CityFormLayout, sprite_6690)};

// The buttons, in the constructor's order: the production's first, of its
// own class.
constexpr uint32_t buttons[] = {offsetof(CityFormLayout, production_button), offsetof(CityFormLayout, city_view_button),
                                offsetof(CityFormLayout, close_button),      offsetof(CityFormLayout, next_button),
                                offsetof(CityFormLayout, previous_button),   offsetof(CityFormLayout, hurry_button),
                                offsetof(CityFormLayout, draft_button),      offsetof(CityFormLayout, governor_button),
                                offsetof(CityFormLayout, resources_button)};

// A list's class's four vtables: its own, its form base's and that form's
// surface's, and its list part's.
struct ListClass {
	Vtable own, form, surface, part;
};
constexpr ListClass city_list{CIV3_VTABLE(city_list_vtable), CIV3_VTABLE(city_list_form_vtable),
                              CIV3_VTABLE(city_list_surface_vtable), CIV3_VTABLE(city_list_part_vtable)};
constexpr ListClass production_list{CIV3_VTABLE(production_list_vtable), CIV3_VTABLE(production_list_form_vtable),
                                    CIV3_VTABLE(production_list_surface_vtable), CIV3_VTABLE(production_list_part_vtable)};
constexpr ListClass improvements_list{CIV3_VTABLE(improvements_list_vtable), CIV3_VTABLE(improvements_list_form_vtable),
                                      CIV3_VTABLE(improvements_list_surface_vtable),
                                      CIV3_VTABLE(improvements_list_part_vtable)};

// The class's vtables put in the list, through its vbtable, and its
// vtordisps cleared.
void install(TaggedListBox list, const ListClass& k) {
	const ListBox box = list.box();
	box.vtable() = k.own;
	box.window().window().vtable() = k.form;
	box.window().surface().vtable() = k.surface;
	box.base().vtable() = k.part;
	box.window().vtordisp() = 0;
	box.base().vtordisp() = 0;
}

// A list made: its vbptr, its virtual bases (its form and its list part,
// where its vbtable places them), the tagged list box without them, then
// the city screen's list class, and the derived one where there is one.
void construct_list(TaggedListBox list, Vtable vbtable, const ListClass* derived) {
	list.box().vbtable() = vbtable;
	civ3::engine::form_construct(list.fixed_form());
	list_part_construct(list.fixed_part());
	tagged_list_box_construct(list, 0u);
	install(list, city_list);
	if (derived) install(list, *derived);
}

// A list ended: the tagged list box's destructor, which takes its form,
// then its list part's and its form's.
void destruct_list(TaggedListBox list) {
	tagged_list_box_destruct(list.fixed_form());
	list_part_destruct(list.fixed_part());
	civ3::engine::form_destruct(list.fixed_form());
}

} // namespace

// A button's destructor, inlined: the button's own vtables put back over a
// derived class's, then its members' and its base's.
void destruct_button(Button button) {
	button.control().form().window().vtable() = CIV3_VTABLE(button_vtable);
	button.control().form().surface().vtable() = CIV3_VTABLE(button_part_vtable);
	civ3::engine::button_destruct_members(button);
	civ3::ui::button_base_destruct(button.as<civ3::Control>());
}

namespace {

// A sprite's destructor, inlined: the sprite's own vtable put back, then
// its release.
void destruct_sprite(Sprite sprite) {
	sprite.vtable() = CIV3_VTABLE(sprite_vtable);
	civ3::engine::sprite_release(sprite);
}

// An array of new[]'s deleting destructor (its slot 0) and its flags of an
// array freed.
constexpr uint32_t delete_array = 3;

} // namespace

CityForm city_form_construct(CityForm self) {
	civ3::engine::form_construct(self.as<civ3::Form>());
	for (const uint32_t at : buttons) {
		const Button b = self.member_at<Button>(at);
		button_construct(b);
		if (b == self.production_button()) {
			b.control().form().window().vtable() = CIV3_VTABLE(city_production_button_vtable);
			b.control().form().surface().vtable() = CIV3_VTABLE(city_production_button_part_vtable);
		}
	}
	civ3::engine::sprite_construct(self.background());
	const auto sprites = [&](const SpriteArray& a) {
		crt::eh_vector_constructor_iterator(self.member_at<Sprite>(a.at).ptr(), Sprite::size, a.count, ::civ3::code_of<&civ3::engine::sprite_construct>(), ::civ3::code_of<&civ3::engine::sprite_destruct>());
	};
	for (uint32_t k = 0; k < 4; ++k) sprites(sprite_arrays[k]);
	civ3::engine::sprite_construct(self.citizens_head());
	civ3::engine::surface_construct(self.surface_59cc());
	sprites(sprite_arrays[4]);
	sprites(sprite_arrays[5]);
	civ3::engine::sprite_construct(self.sprite_6180());
	sprites(sprite_arrays[6]);
	sprites(sprite_arrays[7]);
	for (const uint32_t at : bar_sprites) civ3::engine::sprite_construct(self.member_at<civ3::Sprite>(at));
	civ3::ui::scroll_bar_construct(self.units_scroll_bar());
	construct_list(self.production_list(), CIV3_VTABLE(city_list_vbtable), &production_list);
	construct_list(self.queue_list(), CIV3_VTABLE(queue_list_vbtable), nullptr);
	construct_list(self.improvements_list(), CIV3_VTABLE(improvements_list_vbtable), &improvements_list);
	civ3::engine::form_construct(self.queue_window());
	civ3::engine::animation_construct(self.unit_animation());
	civ3::engine::sprite_construct(self.queue_base());
	self.window().vtable() = CIV3_VTABLE(city_form_vtable);
	self.form().surface().vtable() = CIV3_VTABLE(city_form_surface_vtable);
	self.city() = 0;
	self.unknown_19c4() = 0;
	self.list_shown() = 0;
	self.queue_shown() = 0;
	self.adding_to_queue() = 0;
	self.open() = 0;
	self.tip_shown() = 0;
	self.hover_citizen() = -1;
	self.citizens_due() = 0;
	self.line_copy() = 0;
	self.opener() = 0;
	self.improvement_icons_small() = nullptr;
	self.improvement_icons_large() = nullptr;
	self.luxury_icons() = nullptr;
	for (uint32_t k = 0; k < 19; ++k) self.section_labels()[k] = 0;
	for (uint32_t k = 0; k < 3; ++k) self.city_name_texts()[k] = 0;
	for (uint32_t k = 0; k < 2; ++k) self.culture_texts()[k] = 0;
	for (uint32_t k = 0; k < 3; ++k) self.queue_texts()[k] = 0;
	for (uint32_t k = 0; k < 5; ++k) self.garrison_texts()[k] = 0;
	// The paths it read its art from last: none yet.
	for (uint32_t k = 0; k < 20; ++k) self.paths()[k].bytes()[0] = 0;
	return self;
}

void city_form_destruct(CityForm self) {
	self.window().vtable() = CIV3_VTABLE(city_form_vtable);
	self.form().surface().vtable() = CIV3_VTABLE(city_form_surface_vtable);
	// Its texts of Text\labels.txt, each a block of the heap, and the copy
	// of a line.
	const auto free_text = [&]<class T>(Ptr<T> text) {
		if (const gaddr<void> block = text.get()) {
			crt::operator_delete(block);
			text = nullptr;
		}
	};
	for (uint32_t k = 0; k < 19; ++k) free_text(self.section_labels()[k]);
	for (uint32_t k = 0; k < 3; ++k) free_text(self.city_name_texts()[k]);
	for (uint32_t k = 0; k < 2; ++k) free_text(self.culture_texts()[k]);
	for (uint32_t k = 0; k < 3; ++k) free_text(self.queue_texts()[k]);
	for (uint32_t k = 0; k < 5; ++k) free_text(self.garrison_texts()[k]);
	free_text(self.line_copy());
	// Its arrays of sprites of new[], by their deleting destructors.
	for (Ptr<Sprite> icons : {self.improvement_icons_small(), self.improvement_icons_large(), self.luxury_icons()}) {
		if (const Sprite array = *icons) {
			array.delete_vector(delete_array);
			icons = nullptr;
		}
	}
	destruct_sprite(self.queue_base());
	civ3::engine::animation_destruct(self.unit_animation());
	civ3::engine::form_destruct(self.queue_window());
	destruct_list(self.improvements_list());
	destruct_list(self.queue_list());
	destruct_list(self.production_list());
	// The scroll bar's destructor, which the original inlines but for its
	// first button's.
	const ScrollBar units = self.units_scroll_bar();
	units.form().window().vtable() = CIV3_VTABLE(scroll_bar_vtable);
	units.form().surface().vtable() = CIV3_VTABLE(scroll_bar_part_vtable);
	civ3::ui::scroll_bar_reset(units);
	destruct_button(units.last());
	civ3::ui::button_destruct(units.first());
	civ3::engine::form_destruct(units.as<civ3::Form>());
	for (size_t k = std::size(bar_sprites); k-- > 0;) destruct_sprite(self.member_at<Sprite>(bar_sprites[k]));
	const auto sprites = [&](const SpriteArray& a) {
		crt::eh_vector_destructor_iterator(self.member_at<Sprite>(a.at).ptr(), Sprite::size, a.count, ::civ3::code_of<&civ3::engine::sprite_destruct>());
	};
	sprites(sprite_arrays[7]);
	sprites(sprite_arrays[6]);
	destruct_sprite(self.sprite_6180());
	sprites(sprite_arrays[5]);
	sprites(sprite_arrays[4]);
	civ3::engine::surface_destruct(self.surface_59cc());
	destruct_sprite(self.citizens_head());
	for (int32_t k = 4; k-- > 0;) sprites(sprite_arrays[k]);
	destruct_sprite(self.background());
	for (size_t k = std::size(buttons); k-- > 0;) destruct_button(self.member_at<Button>(buttons[k]));
	civ3::engine::form_destruct(self.as<civ3::Form>());
}

CityForm city_form_delete(CityForm self, uint32_t flags) {
	city_form_destruct(self);
	if (flags & 1) crt::operator_delete(self.ptr());
	return self;
}

} // namespace civ3::ui

namespace {

using civ3::Form;
using civ3::ListBox;
using civ3::TaggedListBox;

// A list's form base's slots enter with `this` its form, past its
// vtordisp; its list part's (TaggedListBox::part_at) and its surface's
// slots reach the tagged list box from theirs.
TaggedListBox list_of(Form base) {
	return TaggedListBox::from_form(Form::of_vtordisp(base));
}
TaggedListBox list_of_part(civ3::ListBoxBase base) {
	return TaggedListBox::from_part(base.adjusted_this());
}
// The `this` that the list box's own methods of its form take: where a list
// box's own class has its form (ListBox::form_at from the box), 0x10 bytes
// before the tagged list box's form.
Form box_form(TaggedListBox list) { return list.box().standalone_form(); }
Form box_this(Form base) { return box_form(list_of(base)); }
// The same of its list part's slots: where a list box's own class has its
// list part (ListBox::base_at from the box).
civ3::ListBoxBase box_part(civ3::ListBoxBase base) { return list_of_part(base).box().standalone_part(); }

// A list of the screen's deleted, `this` its form: the tagged list box's
// destructor, then its list part's and its form's, then the list freed
// with `flags`' 1 (the original's 0x00426ed0, which its three thunks jump
// to).
TaggedListBox delete_list(TaggedListBox list, uint32_t flags) {
	civ3::ui::tagged_list_box_destruct(list.fixed_form());
	civ3::ui::list_part_destruct(list.fixed_part());
	civ3::engine::form_destruct(list.fixed_form());
	if (flags & 1) civ3::crt::operator_delete(list.ptr());
	return list;
}

} // namespace

// The global's static constructor, entry 0x0068000c of the C runtime's
// table of initialisers, and the destructor it gives atexit.
uint32_t civ3::ui::city_form_static_initialize() {
	civ3::ui::city_form_construct(civ3::the_city_form());
	return platform::lifetime::on_exit(&civ3::ui::city_form_static_destroy);
}
void civ3::ui::city_form_static_destroy() {
	civ3::ui::city_form_destruct(civ3::the_city_form());
	return;
}
// The deleting destructors of the screen's surface (its second vtable's
// slot 0) and its production button's, from the button's window and its
// surface. The button's destructor is the button's own (button_destruct),
// of which the original calls a copy, 0x00416800.
civ3::CityForm civ3::ui::city_form_surface_delete(Surface surface, uint32_t flags) {
	return civ3::ui::city_form_delete(Form::from_surface(surface).as<civ3::CityForm>(), flags);
}
civ3::Button civ3::ui::city_production_button_delete(Button self, uint32_t flags) {
	civ3::ui::destruct_button(self);
	if (flags & 1) civ3::crt::operator_delete(self.ptr());
	return self;
}
civ3::Button civ3::ui::city_production_button_part_delete(Surface surface, uint32_t flags) {
	return city_production_button_delete(Form::from_surface(surface).as<Button>(), flags);
}
// The scroll bar's deleting destructors, from its window and its surface.
civ3::ScrollBar civ3::ui::scroll_bar_delete(ScrollBar self, uint32_t flags) {
	civ3::ui::scroll_bar_destruct(self);
	if (flags & 1) civ3::crt::operator_delete(self.ptr());
	return self;
}
civ3::ScrollBar civ3::ui::scroll_bar_part_delete(Surface surface, uint32_t flags) {
	return scroll_bar_delete(Form::from_surface(surface).as<ScrollBar>(), flags);
}
// The screen's poll (its vtable's slot 0x118): the network's messages
// handled, then, in a network game, the screen closed where it shows
// another's city and the player cannot work it (the debug bits' 4, which
// a network game clears), or shows none while open. It returns 1.
uint32_t civ3::ui::city_form_poll(const civ3::CityForm self) {
	civ3::net::poll();
	const auto multiplayer = [&] { return static_cast<uint8_t>(civ3::net::is_multiplayer()) != 0; };
	if (!multiplayer()) return 1;
	if (self.city()) {
		if (civ3::City(self.city()).owner() == static_cast<uint32_t>(civ3::the_main_screen().screen_player().get())) return 1;
		if (multiplayer()) return 1;
		civ3::Game game = civ3::the_game();
		if (multiplayer()) game.debug_bits() &= ~0x0cu;
		if ((game.debug_bits() & 4) != 4) return 1;
	}
	if (self.open()) civ3::ui::city_form_close(self);
	return 1;
}
// The deleting destructors of the screen's lists, from their form, their
// surface and their list part (each through its vtordisp).
civ3::TaggedListBox civ3::ui::city_list_delete(Form base, uint32_t flags) { return delete_list(list_of(base), flags); }
civ3::TaggedListBox civ3::ui::city_list_surface_delete(Surface base, uint32_t flags) {
	const Form form = Form::from_surface(base);
	return delete_list(TaggedListBox::from_form(form.adjusted_this()), flags);
}
civ3::TaggedListBox civ3::ui::city_list_part_delete(civ3::ListBoxBase base, uint32_t flags) { return delete_list(list_of_part(base), flags); }
// The lists' form slots that are the list box's, by their offsets in the
// form's vtable.
civ3::gaddr<civ3::ScrollBar> civ3::ui::tagged_list_box_slot_18(Form base) { return civ3::ui::control_parent_slot_20(box_this(base)); }
uint32_t civ3::ui::tagged_list_box_slot_1c(Form base, uint32_t attach) {
	return civ3::ui::control_parent_slot_24(box_this(base), attach);
}
uint32_t civ3::ui::tagged_list_box_slot_58(Form base) { return civ3::ui::list_box_paint(box_this(base)); }
uint32_t civ3::ui::tagged_list_box_slot_64(Form base, int32_t delta, uint32_t keys, uint32_t position) {
	civ3::ui::list_box_wheel(box_this(base), delta, keys, position);
	return 0u;
}
uint32_t civ3::ui::tagged_list_box_slot_6c(Form base, uint32_t x, uint32_t y) {
	civ3::ui::list_box_mouse_move(box_this(base), static_cast<int32_t>(x), static_cast<int32_t>(y));
	return 0u;
}
uint32_t civ3::ui::tagged_list_box_slot_70(Form base, uint32_t x, uint32_t y) {
	civ3::ui::list_box_forget_hover(box_this(base), x, y);
	return 0u;
}
uint32_t civ3::ui::tagged_list_box_slot_74(Form base, uint32_t x, uint32_t y) {
	civ3::ui::list_box_parent_slot_74(box_this(base), x, y);
	return 0u;
}
uint32_t civ3::ui::tagged_list_box_slot_78(Form base, uint32_t x, uint32_t y) {
	civ3::ui::list_box_mouse_down(box_this(base), static_cast<int32_t>(x), static_cast<int32_t>(y));
	return 0u;
}
uint32_t civ3::ui::tagged_list_box_slot_98(Form base, uint32_t row, uint32_t value) {
	civ3::ui::list_box_chosen(box_this(base), row, value);
	return 0u;
}
uint32_t civ3::ui::tagged_list_box_slot_9c(Form base, uint32_t first, uint32_t second) {
	return civ3::ui::list_box_notice_98(box_this(base), first, second);
}
uint32_t civ3::ui::tagged_list_box_slot_e4(Form base, uint32_t first, uint32_t second) {
	return civ3::ui::list_box_form_slot_e8(box_this(base), first, second);
}
uint32_t civ3::ui::tagged_list_box_slot_e8(Form base, int32_t direction, int32_t count) {
	civ3::ui::list_box_scroll(box_this(base), direction, count);
	return 0u;
}
uint32_t civ3::ui::tagged_list_box_slot_f0(Form, uint32_t focused) {
	civ3::engine::engine_noop_argument(focused);
	return 0u;
}
uint32_t civ3::ui::tagged_list_box_part_attach(civ3::ListBoxBase base, civ3::Window parent, int32_t x, int32_t y, uint32_t flags) {
	return static_cast<uint32_t>(civ3::ui::list_box_attach(box_part(base), parent, x, y, flags));
}
uint32_t civ3::ui::tagged_list_box_part_paint(civ3::ListBoxBase base) {
	return civ3::ui::list_box_paint(box_form(list_of_part(base)));
}
// A key down in a list (its form's slot 0x90): the arrows and the keypad's
// 2, 4, 6 and 8 are its parent's (the parent's key down, with 0 and the
// key), which the list keeps (TaggedListBox::parent); others are not
// taken (0).
uint32_t civ3::ui::tagged_list_box_key_down(Form base, uint32_t key) {
	const ::civ3::Window parent = civ3::cast<::civ3::Window>(list_of(base).parent().get());
	const bool arrow = key >= 0x25 && key <= 0x28;
	const bool keypad = key == 0x62 || key == 0x64 || key == 0x66 || key == 0x68;
	if (!parent || !(arrow || keypad)) return 0;
	return parent.key_down(0, static_cast<int32_t>(key));
}
// The improvements list's slots of its own: its 0x74 the vector's no-op
// (0x004c1e80, which pops two), its 0x80 the improvement's popup
// (improvements_list_click), its 0x84 the list box's notice of a press.
uint32_t civ3::ui::improvements_list_slot_74(Form, uint32_t x, uint32_t y) {
	civ3::game::method_noop_2(x, y);
	return 0u;
}
uint32_t civ3::ui::improvements_list_slot_80(Form base, uint32_t x, uint32_t y) {
	return (civ3::ui::improvements_list_click(Form::of_vtordisp(base), x, y), 0u);
}
uint32_t civ3::ui::improvements_list_slot_84(Form base, uint32_t x, uint32_t y) {
	return civ3::ui::list_box_notice_78(box_this(base), x, y);
}
