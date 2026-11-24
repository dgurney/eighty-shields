// The city screen's life (civ3/include/civ3/ui/city_form.h): the global's
// static constructor and the destructor it gives atexit, the constructor
// and destructor of the form and its members, the deleting destructors of
// its classes, and the thunks of its vtables' slots.
//
// The constructor and the destructor keep the original's exception state
// out: guest exceptions are never dispatched (docs/ARCHITECTURE.md,
// "Exceptions"), so the unwind funclets that read it never run.

#include "civ3/net/poll.h"
#include "civ3/crt/runtime.h"
#include "civ3/guest/override.h"
#include "civ3/ui/city_form.h"
#include "civ3/ui/list_part.h"

CIV3_HAND_WRITTEN(atexit);
CIV3_HAND_WRITTEN(form_construct);
CIV3_HAND_WRITTEN(form_destruct);
CIV3_HAND_WRITTEN(button_destruct_members);
CIV3_HAND_WRITTEN(button_base_destruct);
CIV3_HAND_WRITTEN(sprite_construct);
CIV3_HAND_WRITTEN(sprite_release);
CIV3_HAND_WRITTEN(surface_construct);
CIV3_HAND_WRITTEN(surface_destruct);
CIV3_HAND_WRITTEN(scroll_bar_construct);
CIV3_HAND_WRITTEN(scroll_bar_reset);
CIV3_HAND_WRITTEN(button_destruct);
CIV3_HAND_WRITTEN(animation_construct);
CIV3_HAND_WRITTEN(animation_destruct);
CIV3_HAND_WRITTEN(is_multiplayer);
CIV3_HAND_WRITTEN(scroll_bar_destruct);
CIV3_HAND_WRITTEN(list_box_paint);
CIV3_HAND_WRITTEN(list_box_mouse_move);
CIV3_HAND_WRITTEN(list_box_mouse_down);
CIV3_HAND_WRITTEN(engine_noop_argument);
CIV3_HAND_WRITTEN(method_noop_2);
CIV3_HAND_WRITTEN(improvements_list_click);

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
	uint32_t own, form, surface, part;
};
constexpr ListClass city_list{globals::city_list_vtable, globals::city_list_form_vtable,
                              globals::city_list_surface_vtable, globals::city_list_part_vtable};
constexpr ListClass production_list{globals::production_list_vtable, globals::production_list_form_vtable,
                                    globals::production_list_surface_vtable, globals::production_list_part_vtable};
constexpr ListClass improvements_list{globals::improvements_list_vtable, globals::improvements_list_form_vtable,
                                      globals::improvements_list_surface_vtable,
                                      globals::improvements_list_part_vtable};

// A virtual base's vtordisp, the dword before it.
Field<uint32_t> vtordisp(rc::Cpu& c, uint32_t base) { return {c.mem, base - 4}; }

// The class's vtables put in the list, through its vbtable, and its
// vtordisps cleared.
void install(rc::Cpu& c, TaggedListBox list, const ListClass& k) {
	const ListBox box = list.box();
	box.vtable() = k.own;
	box.window().window().vtable() = k.form;
	box.window().surface().vtable() = k.surface;
	box.base().vtable() = k.part;
	vtordisp(c, box.window().addr) = 0;
	vtordisp(c, box.base().addr) = 0;
}

// A list made: its vbptr, its virtual bases (its form and its list part,
// where its vbtable places them), the tagged list box without them, then
// the city screen's list class, and the derived one where there is one.
void construct_list(rc::Cpu& c, TaggedListBox list, uint32_t vbtable, const ListClass* derived) {
	list.box().vbtable() = vbtable;
	call_method(c, civ3_form_construct, list.addr + TaggedListBox::form_at);
	direct<list_part_construct>(c, ListBoxBase(c, list.addr + TaggedListBox::part_at));
	direct<tagged_list_box_construct>(c, list, 0u);
	install(c, list, city_list);
	if (derived) install(c, list, *derived);
}

// A list ended: the tagged list box's destructor, which takes its form,
// then its list part's and its form's.
void destruct_list(rc::Cpu& c, TaggedListBox list) {
	direct<tagged_list_box_destruct>(c, Form(c, list.addr + TaggedListBox::form_at));
	direct<list_part_destruct>(c, ListBoxBase(c, list.addr + TaggedListBox::part_at));
	call_method(c, civ3_form_destruct, list.addr + TaggedListBox::form_at);
}

} // namespace

// A button's destructor, inlined: the button's own vtables put back over a
// derived class's, then its members' and its base's.
void destruct_button(rc::Cpu& c, Button button) {
	button.control().form().window().vtable() = globals::button_vtable;
	button.control().form().surface().vtable() = globals::button_part_vtable;
	call_method(c, civ3_button_destruct_members, button.addr);
	call_method(c, civ3_button_base_destruct, button.addr);
}

namespace {

// A sprite's destructor, inlined: the sprite's own vtable put back, then
// its release.
void destruct_sprite(rc::Cpu& c, Sprite sprite) {
	sprite.vtable() = globals::sprite_vtable;
	call_method(c, civ3_sprite_release, sprite.addr);
}

// An array of new[]'s deleting destructor (its slot 0) and its flags of an
// array freed.
constexpr uint32_t deleting_destructor = 0, delete_array = 3;

} // namespace

CityForm city_form_construct(rc::Cpu& c, CityForm self) {
	call_method(c, civ3_form_construct, self.addr);
	for (const uint32_t at : buttons) {
		const Button b(c, self.addr + at);
		direct<button_construct>(c, b);
		if (b == self.production_button()) {
			b.control().form().window().vtable() = globals::city_production_button_vtable;
			b.control().form().surface().vtable() = globals::city_production_button_part_vtable;
		}
	}
	call_method(c, civ3_sprite_construct, self.background().addr);
	const auto sprites = [&](const SpriteArray& a) {
		direct<crt::eh_vector_constructor_iterator>(c, gaddr<void>(self.addr + a.at), Sprite::size, a.count,
		                                            entries::sprite_construct, entries::sprite_destruct);
	};
	for (uint32_t k = 0; k < 4; ++k) sprites(sprite_arrays[k]);
	call_method(c, civ3_sprite_construct, self.citizens_head().addr);
	call_method(c, civ3_surface_construct, self.surface_59cc().addr);
	sprites(sprite_arrays[4]);
	sprites(sprite_arrays[5]);
	call_method(c, civ3_sprite_construct, self.sprite_6180().addr);
	sprites(sprite_arrays[6]);
	sprites(sprite_arrays[7]);
	for (const uint32_t at : bar_sprites) call_method(c, civ3_sprite_construct, self.addr + at);
	call_method(c, civ3_scroll_bar_construct, self.units_scroll_bar().addr);
	construct_list(c, self.production_list(), globals::city_list_vbtable, &production_list);
	construct_list(c, self.queue_list(), globals::queue_list_vbtable, nullptr);
	construct_list(c, self.improvements_list(), globals::improvements_list_vbtable, &improvements_list);
	call_method(c, civ3_form_construct, self.queue_window().addr);
	call_method(c, civ3_animation_construct, self.unit_animation().addr);
	call_method(c, civ3_sprite_construct, self.queue_base().addr);
	self.window().vtable() = globals::city_form_vtable;
	self.form().surface().vtable() = globals::city_form_surface_vtable;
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
	self.improvement_icons_small() = 0;
	self.improvement_icons_large() = 0;
	self.luxury_icons() = 0;
	for (uint32_t k = 0; k < 19; ++k) self.section_labels()[k] = 0;
	for (uint32_t k = 0; k < 3; ++k) self.city_name_texts()[k] = 0;
	for (uint32_t k = 0; k < 2; ++k) self.culture_texts()[k] = 0;
	for (uint32_t k = 0; k < 3; ++k) self.queue_texts()[k] = 0;
	for (uint32_t k = 0; k < 5; ++k) self.garrison_texts()[k] = 0;
	// The paths it read its art from last: none yet.
	for (uint32_t k = 0; k < 20; ++k) rc::wr8(c.mem, self.paths()[k].addr, 0);
	return self;
}

void city_form_destruct(rc::Cpu& c, CityForm self) {
	self.window().vtable() = globals::city_form_vtable;
	self.form().surface().vtable() = globals::city_form_surface_vtable;
	// Its texts of Text\labels.txt, each a block of the heap, and the copy
	// of a line.
	const auto free_text = [&](Field<uint32_t> text) {
		if (const uint32_t block = text.get()) {
			direct<crt::operator_delete>(c, gaddr<void>(block));
			text = 0;
		}
	};
	for (uint32_t k = 0; k < 19; ++k) free_text(self.section_labels()[k]);
	for (uint32_t k = 0; k < 3; ++k) free_text(self.city_name_texts()[k]);
	for (uint32_t k = 0; k < 2; ++k) free_text(self.culture_texts()[k]);
	for (uint32_t k = 0; k < 3; ++k) free_text(self.queue_texts()[k]);
	for (uint32_t k = 0; k < 5; ++k) free_text(self.garrison_texts()[k]);
	free_text(self.line_copy());
	// Its arrays of sprites of new[], by their deleting destructors.
	for (Field<uint32_t> icons : {self.improvement_icons_small(), self.improvement_icons_large(), self.luxury_icons()}) {
		if (const uint32_t array = icons) {
			call_virtual(c, array, deleting_destructor, {delete_array});
			icons = 0;
		}
	}
	destruct_sprite(c, self.queue_base());
	call_method(c, civ3_animation_destruct, self.unit_animation().addr);
	call_method(c, civ3_form_destruct, self.queue_window().addr);
	destruct_list(c, self.improvements_list());
	destruct_list(c, self.queue_list());
	destruct_list(c, self.production_list());
	// The scroll bar's destructor, which the original inlines but for its
	// first button's.
	const ScrollBar units = self.units_scroll_bar();
	units.form().window().vtable() = globals::scroll_bar_vtable;
	units.form().surface().vtable() = globals::scroll_bar_part_vtable;
	call_method(c, civ3_scroll_bar_reset, units.addr);
	destruct_button(c, units.last());
	call_method(c, civ3_button_destruct, units.first().addr);
	call_method(c, civ3_form_destruct, units.addr);
	for (size_t k = std::size(bar_sprites); k-- > 0;) destruct_sprite(c, Sprite(c, self.addr + bar_sprites[k]));
	const auto sprites = [&](const SpriteArray& a) {
		direct<crt::eh_vector_destructor_iterator>(c, gaddr<void>(self.addr + a.at), Sprite::size, a.count,
		                                           entries::sprite_destruct);
	};
	sprites(sprite_arrays[7]);
	sprites(sprite_arrays[6]);
	destruct_sprite(c, self.sprite_6180());
	sprites(sprite_arrays[5]);
	sprites(sprite_arrays[4]);
	call_method(c, civ3_surface_destruct, self.surface_59cc().addr);
	destruct_sprite(c, self.citizens_head());
	for (int32_t k = 4; k-- > 0;) sprites(sprite_arrays[k]);
	destruct_sprite(c, self.background());
	for (size_t k = std::size(buttons); k-- > 0;) destruct_button(c, Button(c, self.addr + buttons[k]));
	call_method(c, civ3_form_destruct, self.addr);
}

CityForm city_form_delete(rc::Cpu& c, CityForm self, uint32_t flags) {
	direct<city_form_destruct>(c, self);
	if (flags & 1) direct<crt::operator_delete>(c, gaddr<void>(self.addr));
	return self;
}

} // namespace civ3::ui

namespace {

namespace globals = civ3::globals;
using civ3::Form;
using civ3::ListBox;
using civ3::TaggedListBox;

// A list's form base's slots enter with `this` its form, past its
// vtordisp; its list part's (TaggedListBox::part_at) and its surface's
// slots reach the tagged list box from theirs.
TaggedListBox list_of_form(const rc::Cpu& c, uint32_t form) { return {c.mem, form - TaggedListBox::form_at}; }
TaggedListBox list_of(rc::Cpu& c) { return list_of_form(c, Form::of_vtordisp(c, c.ecx).addr); }
TaggedListBox list_of_part(rc::Cpu& c) {
	return {c.mem, Form::of_vtordisp(c, c.ecx).addr - TaggedListBox::part_at};
}
// The `this` that the list box's own methods of its form take: where a list
// box's own class has its form (ListBox::form_at from the box), 0x10 bytes
// before the tagged list box's form.
Form box_form(TaggedListBox list) { return {list.mem, list.box().addr + ListBox::form_at}; }
Form box_this(rc::Cpu& c) { return box_form(list_of(c)); }
// The same of its list part's slots: where a list box's own class has its
// list part (ListBox::base_at from the box).
civ3::ListBoxBase box_part(rc::Cpu& c) { return {c.mem, list_of_part(c).box().addr + ListBox::base_at}; }

// A list of the screen's deleted, `this` its form: the tagged list box's
// destructor, then its list part's and its form's, then the list freed
// with `flags`' 1 (the original's 0x00426ed0, which its three thunks jump
// to).
uint32_t delete_list(rc::Cpu& c, TaggedListBox list, uint32_t flags) {
	const uint32_t form = list.addr + TaggedListBox::form_at;
	civ3::direct<civ3::ui::tagged_list_box_destruct>(c, Form(c, form));
	civ3::direct<civ3::ui::list_part_destruct>(c, civ3::ListBoxBase(c, list.addr + TaggedListBox::part_at));
	civ3::call_method(c, civ3_form_destruct, form);
	if (flags & 1) civ3::direct<civ3::crt::operator_delete>(c, civ3::gaddr<void>(list.addr));
	return list.addr;
}

} // namespace

// The global's static constructor, entry 0x0068000c of the C runtime's
// table of initialisers, and the destructor it gives atexit.
CIV3_CDECL(city_form_static_initialize) {
	civ3::direct<civ3::ui::city_form_construct>(c, civ3::CityForm(c, globals::city_form));
	return civ3::call(c, civ3_atexit, {civ3::entries::city_form_static_destroy});
}

CIV3_CDECL(city_form_static_destroy) {
	civ3::direct<civ3::ui::city_form_destruct>(c, civ3::CityForm(c, globals::city_form));
	return c.eax;
}

CIV3_ADAPTER(city_form_construct, civ3::ui::city_form_construct);
CIV3_ADAPTER(city_form_destruct, civ3::ui::city_form_destruct);
CIV3_ADAPTER(city_form_delete, civ3::ui::city_form_delete);

// The deleting destructors of the screen's surface (its second vtable's
// slot 0) and its production button's, from the button's window and its
// surface. The button's destructor is the button's own (button_destruct),
// of which the original calls a copy, 0x00416800.
CIV3_THISCALL(city_form_surface_delete, 1) {
	return civ3::direct<civ3::ui::city_form_delete>(c, civ3::CityForm(c, c.ecx - Form::surface_at), A(0)).addr;
}
CIV3_THISCALL(city_production_button_delete, 1) {
	const civ3::Button self(c, c.ecx);
	civ3::ui::destruct_button(c, self);
	if (A(0) & 1) civ3::direct<civ3::crt::operator_delete>(c, civ3::gaddr<void>(self.addr));
	return self.addr;
}
CIV3_THISCALL(city_production_button_part_delete, 1) {
	return civ3::call_method(c, civ3_city_production_button_delete, c.ecx - Form::surface_at, {A(0)});
}

// The scroll bar's deleting destructors, from its window and its surface.
CIV3_THISCALL(scroll_bar_delete, 1) {
	const uint32_t self = c.ecx;
	civ3::call_method(c, civ3_scroll_bar_destruct, self);
	if (A(0) & 1) civ3::direct<civ3::crt::operator_delete>(c, civ3::gaddr<void>(self));
	return self;
}
CIV3_THISCALL(scroll_bar_part_delete, 1) {
	return civ3::call_method(c, civ3_scroll_bar_delete, c.ecx - Form::surface_at, {A(0)});
}

// The screen's poll (its vtable's slot 0x118): the network's messages
// handled, then, in a network game, the screen closed where it shows
// another's city and the player cannot work it (the debug bits' 4, which
// a network game clears), or shows none while open. It returns 1.
CIV3_THISCALL(city_form_poll, 0) {
	const civ3::CityForm self(c, c.ecx);
	civ3::direct<civ3::net::poll>(c);
	const auto multiplayer = [&] { return static_cast<uint8_t>(civ3::call(c, civ3_is_multiplayer)) != 0; };
	if (!multiplayer()) return 1;
	if (self.city()) {
		if (civ3::City(c, self.city()).owner() == rc::rd32(c.mem, globals::screen_player)) return 1;
		if (multiplayer()) return 1;
		civ3::Game game = civ3::the_game(c);
		if (multiplayer()) game.debug_bits() &= ~0x0cu;
		if ((game.debug_bits() & 4) != 4) return 1;
	}
	if (self.open()) civ3::direct<civ3::ui::city_form_close>(c, self);
	return 1;
}

// The deleting destructors of the screen's lists, from their form, their
// surface and their list part (each through its vtordisp).
CIV3_THISCALL(city_list_delete, 1) { return delete_list(c, list_of(c), A(0)); }
CIV3_THISCALL(city_list_surface_delete, 1) {
	return delete_list(c, list_of_form(c, Form::of_vtordisp(c, c.ecx - Form::surface_at).addr), A(0));
}
CIV3_THISCALL(city_list_part_delete, 1) { return delete_list(c, list_of_part(c), A(0)); }

// The lists' form slots that are the list box's, by their offsets in the
// form's vtable.
CIV3_THISCALL(tagged_list_box_slot_18, 0) { return civ3::direct<civ3::ui::control_parent_slot_20>(c, box_this(c)); }
CIV3_THISCALL(tagged_list_box_slot_1c, 1) {
	return civ3::direct<civ3::ui::control_parent_slot_24>(c, box_this(c), A(0));
}
CIV3_THISCALL(tagged_list_box_slot_58, 0) { return civ3::call_method(c, civ3_list_box_paint, box_this(c).addr); }
CIV3_THISCALL(tagged_list_box_slot_64, 3) {
	civ3::direct<civ3::ui::list_box_wheel>(c, box_this(c), static_cast<int32_t>(A(0)), A(1), A(2));
	return c.eax;
}
CIV3_THISCALL(tagged_list_box_slot_6c, 2) {
	civ3::call_method(c, civ3_list_box_mouse_move, box_this(c).addr, {A(0), A(1)});
	return c.eax;
}
CIV3_THISCALL(tagged_list_box_slot_70, 2) {
	civ3::direct<civ3::ui::list_box_forget_hover>(c, box_this(c), A(0), A(1));
	return c.eax;
}
CIV3_THISCALL(tagged_list_box_slot_74, 2) {
	civ3::direct<civ3::ui::list_box_parent_slot_74>(c, box_this(c), A(0), A(1));
	return c.eax;
}
CIV3_THISCALL(tagged_list_box_slot_78, 2) {
	civ3::call_method(c, civ3_list_box_mouse_down, box_this(c).addr, {A(0), A(1)});
	return c.eax;
}
CIV3_THISCALL(tagged_list_box_slot_98, 2) {
	civ3::direct<civ3::ui::list_box_chosen>(c, box_this(c), A(0), A(1));
	return c.eax;
}
CIV3_THISCALL(tagged_list_box_slot_9c, 2) {
	return civ3::direct<civ3::ui::list_box_notice_98>(c, box_this(c), A(0), A(1));
}
CIV3_THISCALL(tagged_list_box_slot_e4, 2) {
	return civ3::direct<civ3::ui::list_box_form_slot_e8>(c, box_this(c), A(0), A(1));
}
CIV3_THISCALL(tagged_list_box_slot_e8, 2) {
	civ3::direct<civ3::ui::list_box_scroll>(c, box_this(c), static_cast<int32_t>(A(0)), static_cast<int32_t>(A(1)));
	return c.eax;
}
CIV3_THISCALL(tagged_list_box_slot_f0, 1) {
	civ3::call(c, civ3_engine_noop_argument, {A(0)});
	return c.eax;
}
CIV3_THISCALL(tagged_list_box_part_attach, 4) {
	return static_cast<uint32_t>(civ3::direct<civ3::ui::list_box_attach>(
	    c, box_part(c), A(0), static_cast<int32_t>(A(1)), static_cast<int32_t>(A(2)), A(3)));
}
CIV3_THISCALL(tagged_list_box_part_paint, 0) {
	return civ3::call_method(c, civ3_list_box_paint, box_form(list_of_part(c)).addr);
}

// A key down in a list (its form's slot 0x90): the arrows and the keypad's
// 2, 4, 6 and 8 are its parent's (the parent's key down, with 0 and the
// key), which the list keeps (TaggedListBox::parent); others are not
// taken (0).
CIV3_THISCALL(tagged_list_box_key_down, 1) {
	const uint32_t parent = list_of(c).parent();
	const uint32_t key = A(0);
	const bool arrow = key >= 0x25 && key <= 0x28;
	const bool keypad = key == 0x62 || key == 0x64 || key == 0x66 || key == 0x68;
	if (!parent || !(arrow || keypad)) return 0;
	return civ3::call_virtual(c, parent, civ3::Window::key_down_slot, {0, key});
}

// The improvements list's slots of its own: its 0x74 the vector's no-op
// (0x004c1e80, which pops two), its 0x80 the improvement's popup
// (improvements_list_click), its 0x84 the list box's notice of a press.
CIV3_THISCALL(improvements_list_slot_74, 2) {
	return civ3::call_method(c, civ3_method_noop_2, Form::of_vtordisp(c, c.ecx).addr, {A(0), A(1)});
}
CIV3_THISCALL(improvements_list_slot_80, 2) {
	return civ3::call_method(c, civ3_improvements_list_click, Form::of_vtordisp(c, c.ecx).addr, {A(0), A(1)});
}
CIV3_THISCALL(improvements_list_slot_84, 2) {
	return civ3::direct<civ3::ui::list_box_notice_78>(c, box_this(c), A(0), A(1));
}
