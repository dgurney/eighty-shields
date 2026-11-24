// The city screen's life (civ3/include/civ3/ui/city_form.h): the global's
// static constructor and the destructor it gives atexit, the constructor
// and destructor of the form and its members, the deleting destructors of
// its classes, and the thunks of its vtables' slots.
//
// The constructor and the destructor keep the original's exception state
// out: guest exceptions are never dispatched (docs/ARCHITECTURE.md,
// "Exceptions"), so the unwind funclets that read it never run.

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
constexpr ListClass city_list{CIV3_VTABLE(city_list_vtable).addr, CIV3_VTABLE(city_list_form_vtable).addr,
                              CIV3_VTABLE(city_list_surface_vtable).addr, CIV3_VTABLE(city_list_part_vtable).addr};
constexpr ListClass production_list{CIV3_VTABLE(production_list_vtable).addr, CIV3_VTABLE(production_list_form_vtable).addr,
                                    CIV3_VTABLE(production_list_surface_vtable).addr, CIV3_VTABLE(production_list_part_vtable).addr};
constexpr ListClass improvements_list{CIV3_VTABLE(improvements_list_vtable).addr, CIV3_VTABLE(improvements_list_form_vtable).addr,
                                      CIV3_VTABLE(improvements_list_surface_vtable).addr,
                                      CIV3_VTABLE(improvements_list_part_vtable).addr};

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
void construct_list(rc::Cpu& c, TaggedListBox list, uint32_t vbtable, const ListClass* derived) {
	list.box().vbtable() = vbtable;
	civ3::direct<civ3::engine::form_construct>(c, list.fixed_form());
	direct<list_part_construct>(c, list.fixed_part());
	direct<tagged_list_box_construct>(c, list, 0u);
	install(list, city_list);
	if (derived) install(list, *derived);
}

// A list ended: the tagged list box's destructor, which takes its form,
// then its list part's and its form's.
void destruct_list(rc::Cpu& c, TaggedListBox list) {
	direct<tagged_list_box_destruct>(c, list.fixed_form());
	direct<list_part_destruct>(c, list.fixed_part());
	civ3::direct<civ3::engine::form_destruct>(c, list.fixed_form());
}

} // namespace

// A button's destructor, inlined: the button's own vtables put back over a
// derived class's, then its members' and its base's.
void destruct_button(rc::Cpu& c, Button button) {
	button.control().form().window().vtable() = CIV3_VTABLE(button_vtable).addr;
	button.control().form().surface().vtable() = CIV3_VTABLE(button_part_vtable).addr;
	civ3::direct<civ3::engine::button_destruct_members>(c, civ3::Button(c, button.addr));
	civ3::direct<civ3::ui::button_base_destruct>(c, civ3::Control(c, button.addr));
}

namespace {

// A sprite's destructor, inlined: the sprite's own vtable put back, then
// its release.
void destruct_sprite(rc::Cpu& c, Sprite sprite) {
	sprite.vtable() = CIV3_VTABLE(sprite_vtable);
	civ3::direct<civ3::engine::sprite_release>(c, civ3::Sprite(c, sprite.addr));
}

// An array of new[]'s deleting destructor (its slot 0) and its flags of an
// array freed.
constexpr uint32_t delete_array = 3;

} // namespace

CityForm city_form_construct(rc::Cpu& c, CityForm self) {
	civ3::direct<civ3::engine::form_construct>(c, civ3::Form(c, self.addr));
	for (const uint32_t at : buttons) {
		const Button b(c, self.addr + at);
		direct<button_construct>(c, b);
		if (b == self.production_button()) {
			b.control().form().window().vtable() = CIV3_VTABLE(city_production_button_vtable).addr;
			b.control().form().surface().vtable() = CIV3_VTABLE(city_production_button_part_vtable).addr;
		}
	}
	civ3::direct<civ3::engine::sprite_construct>(c, civ3::Sprite(c, self.background().addr));
	const auto sprites = [&](const SpriteArray& a) {
		direct<crt::eh_vector_constructor_iterator>(c, gaddr<void>(self.addr + a.at), Sprite::size, a.count,
		                                            ::civ3::code_of<&civ3::engine::sprite_construct>().addr, ::civ3::code_of<&civ3::engine::sprite_destruct>().addr);
	};
	for (uint32_t k = 0; k < 4; ++k) sprites(sprite_arrays[k]);
	civ3::direct<civ3::engine::sprite_construct>(c, civ3::Sprite(c, self.citizens_head().addr));
	civ3::direct<civ3::engine::surface_construct>(c, civ3::Surface(c, self.surface_59cc().addr));
	sprites(sprite_arrays[4]);
	sprites(sprite_arrays[5]);
	civ3::direct<civ3::engine::sprite_construct>(c, civ3::Sprite(c, self.sprite_6180().addr));
	sprites(sprite_arrays[6]);
	sprites(sprite_arrays[7]);
	for (const uint32_t at : bar_sprites) civ3::direct<civ3::engine::sprite_construct>(c,
		civ3::Sprite(c, self.addr + at));
	civ3::direct<civ3::ui::scroll_bar_construct>(c, civ3::ScrollBar(c, self.units_scroll_bar().addr));
	construct_list(c, self.production_list(), CIV3_VTABLE(city_list_vbtable).addr, &production_list);
	construct_list(c, self.queue_list(), CIV3_VTABLE(queue_list_vbtable).addr, nullptr);
	construct_list(c, self.improvements_list(), CIV3_VTABLE(improvements_list_vbtable).addr, &improvements_list);
	civ3::direct<civ3::engine::form_construct>(c, civ3::Form(c, self.queue_window().addr));
	civ3::direct<civ3::engine::animation_construct>(c, civ3::Animation(c, self.unit_animation().addr));
	civ3::direct<civ3::engine::sprite_construct>(c, civ3::Sprite(c, self.queue_base().addr));
	self.window().vtable() = CIV3_VTABLE(city_form_vtable).addr;
	self.form().surface().vtable() = CIV3_VTABLE(city_form_surface_vtable).addr;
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

void city_form_destruct(rc::Cpu& c, CityForm self) {
	self.window().vtable() = CIV3_VTABLE(city_form_vtable).addr;
	self.form().surface().vtable() = CIV3_VTABLE(city_form_surface_vtable).addr;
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
	for (Ptr<Sprite> icons : {self.improvement_icons_small(), self.improvement_icons_large(), self.luxury_icons()}) {
		if (const uint32_t array = icons.get()) {
			Sprite(c, array).delete_vector(c, delete_array);
			icons = nullptr;
		}
	}
	destruct_sprite(c, self.queue_base());
	civ3::direct<civ3::engine::animation_destruct>(c, civ3::Animation(c, self.unit_animation().addr));
	civ3::direct<civ3::engine::form_destruct>(c, civ3::Form(c, self.queue_window().addr));
	destruct_list(c, self.improvements_list());
	destruct_list(c, self.queue_list());
	destruct_list(c, self.production_list());
	// The scroll bar's destructor, which the original inlines but for its
	// first button's.
	const ScrollBar units = self.units_scroll_bar();
	units.form().window().vtable() = CIV3_VTABLE(scroll_bar_vtable).addr;
	units.form().surface().vtable() = CIV3_VTABLE(scroll_bar_part_vtable).addr;
	civ3::direct<civ3::ui::scroll_bar_reset>(c, civ3::ScrollBar(c, units.addr));
	destruct_button(c, units.last());
	civ3::direct<civ3::ui::button_destruct>(c, civ3::Button(c, units.first().addr));
	civ3::direct<civ3::engine::form_destruct>(c, civ3::Form(c, units.addr));
	for (size_t k = std::size(bar_sprites); k-- > 0;) destruct_sprite(c, Sprite(c, self.addr + bar_sprites[k]));
	const auto sprites = [&](const SpriteArray& a) {
		direct<crt::eh_vector_destructor_iterator>(c, gaddr<void>(self.addr + a.at), Sprite::size, a.count,
		                                           ::civ3::code_of<&civ3::engine::sprite_destruct>().addr);
	};
	sprites(sprite_arrays[7]);
	sprites(sprite_arrays[6]);
	destruct_sprite(c, self.sprite_6180());
	sprites(sprite_arrays[5]);
	sprites(sprite_arrays[4]);
	civ3::direct<civ3::engine::surface_destruct>(c, civ3::Surface(c, self.surface_59cc().addr));
	destruct_sprite(c, self.citizens_head());
	for (int32_t k = 4; k-- > 0;) sprites(sprite_arrays[k]);
	destruct_sprite(c, self.background());
	for (size_t k = std::size(buttons); k-- > 0;) destruct_button(c, Button(c, self.addr + buttons[k]));
	civ3::direct<civ3::engine::form_destruct>(c, civ3::Form(c, self.addr));
}

CityForm city_form_delete(rc::Cpu& c, CityForm self, uint32_t flags) {
	direct<city_form_destruct>(c, self);
	if (flags & 1) direct<crt::operator_delete>(c, gaddr<void>(self.addr));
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
TaggedListBox list_of(const rc::Cpu& c, uint32_t base) {
	return TaggedListBox::from_form(Form::of_vtordisp(c, base));
}
TaggedListBox list_of_part(const rc::Cpu& c, uint32_t base) {
	return TaggedListBox::from_part(civ3::ListBoxBase(c, base).adjusted_this());
}
// The `this` that the list box's own methods of its form take: where a list
// box's own class has its form (ListBox::form_at from the box), 0x10 bytes
// before the tagged list box's form.
Form box_form(TaggedListBox list) { return list.box().standalone_form(); }
Form box_this(const rc::Cpu& c, uint32_t base) { return box_form(list_of(c, base)); }
// The same of its list part's slots: where a list box's own class has its
// list part (ListBox::base_at from the box).
civ3::ListBoxBase box_part(const rc::Cpu& c, uint32_t base) { return list_of_part(c, base).box().standalone_part(); }

// A list of the screen's deleted, `this` its form: the tagged list box's
// destructor, then its list part's and its form's, then the list freed
// with `flags`' 1 (the original's 0x00426ed0, which its three thunks jump
// to).
uint32_t delete_list(rc::Cpu& c, TaggedListBox list, uint32_t flags) {
	civ3::direct<civ3::ui::tagged_list_box_destruct>(c, list.fixed_form());
	civ3::direct<civ3::ui::list_part_destruct>(c, list.fixed_part());
	civ3::direct<civ3::engine::form_destruct>(c, list.fixed_form());
	if (flags & 1) civ3::direct<civ3::crt::operator_delete>(c, civ3::gaddr<void>(list.addr));
	return list.addr;
}

} // namespace

// The global's static constructor, entry 0x0068000c of the C runtime's
// table of initialisers, and the destructor it gives atexit.
uint32_t civ3::ui::city_form_static_initialize(rc::Cpu& c) {
	civ3::direct<civ3::ui::city_form_construct>(c, civ3::the_city_form(c));
	return static_cast<uint32_t>(civ3::direct<civ3::crt::atexit>(c, civ3::code_of<&civ3::ui::city_form_static_destroy>()));
}
CIV3_ADAPTER(city_form_static_initialize, civ3::ui::city_form_static_initialize);

void civ3::ui::city_form_static_destroy(rc::Cpu& c) {
	civ3::direct<civ3::ui::city_form_destruct>(c, civ3::the_city_form(c));
	return;
}
CIV3_ADAPTER(city_form_static_destroy, civ3::ui::city_form_static_destroy);

CIV3_ADAPTER(city_form_construct, civ3::ui::city_form_construct);
CIV3_ADAPTER(city_form_destruct, civ3::ui::city_form_destruct);
CIV3_ADAPTER(city_form_delete, civ3::ui::city_form_delete);

// The deleting destructors of the screen's surface (its second vtable's
// slot 0) and its production button's, from the button's window and its
// surface. The button's destructor is the button's own (button_destruct),
// of which the original calls a copy, 0x00416800.
uint32_t civ3::ui::city_form_surface_delete(rc::Cpu& c, uint32_t surface, uint32_t flags) {
	return civ3::direct<civ3::ui::city_form_delete>(c, civ3::CityForm(c, Form::from_surface(Surface(c, surface)).addr), flags).addr;
}
CIV3_ADAPTER(city_form_surface_delete, civ3::ui::city_form_surface_delete);
uint32_t civ3::ui::city_production_button_delete(rc::Cpu& c, Button self, uint32_t flags) {
	civ3::ui::destruct_button(c, self);
	if (flags & 1) civ3::direct<civ3::crt::operator_delete>(c, civ3::gaddr<void>(self.addr));
	return self.addr;
}
CIV3_ADAPTER(city_production_button_delete, civ3::ui::city_production_button_delete);
uint32_t civ3::ui::city_production_button_part_delete(rc::Cpu& c, uint32_t surface, uint32_t flags) {
	return civ3::direct<city_production_button_delete>(c, Button(c, Form::from_surface(Surface(c, surface)).addr), flags);
}
CIV3_ADAPTER(city_production_button_part_delete, civ3::ui::city_production_button_part_delete);

// The scroll bar's deleting destructors, from its window and its surface.
uint32_t civ3::ui::scroll_bar_delete(rc::Cpu& c, ScrollBar self, uint32_t flags) {
	civ3::direct<civ3::ui::scroll_bar_destruct>(c, civ3::ScrollBar(c, self.addr));
	if (flags & 1) civ3::direct<civ3::crt::operator_delete>(c, civ3::gaddr<void>(self.addr));
	return self.addr;
}
CIV3_ADAPTER(scroll_bar_delete, civ3::ui::scroll_bar_delete);
uint32_t civ3::ui::scroll_bar_part_delete(rc::Cpu& c, uint32_t surface, uint32_t flags) {
	return civ3::direct<scroll_bar_delete>(c, ScrollBar(c, Form::from_surface(Surface(c, surface)).addr), flags);
}
CIV3_ADAPTER(scroll_bar_part_delete, civ3::ui::scroll_bar_part_delete);

// The screen's poll (its vtable's slot 0x118): the network's messages
// handled, then, in a network game, the screen closed where it shows
// another's city and the player cannot work it (the debug bits' 4, which
// a network game clears), or shows none while open. It returns 1.
uint32_t civ3::ui::city_form_poll(rc::Cpu& c, const civ3::CityForm self) {
	civ3::direct<civ3::net::poll>(c);
	const auto multiplayer = [&] { return static_cast<uint8_t>(civ3::direct<civ3::net::is_multiplayer>(c)) != 0; };
	if (!multiplayer()) return 1;
	if (self.city()) {
		if (civ3::City(c, self.city()).owner() == static_cast<uint32_t>(civ3::the_main_screen(c).screen_player().get())) return 1;
		if (multiplayer()) return 1;
		civ3::Game game = civ3::the_game(c);
		if (multiplayer()) game.debug_bits() &= ~0x0cu;
		if ((game.debug_bits() & 4) != 4) return 1;
	}
	if (self.open()) civ3::direct<civ3::ui::city_form_close>(c, self);
	return 1;
}
CIV3_ADAPTER(city_form_poll, civ3::ui::city_form_poll);

// The deleting destructors of the screen's lists, from their form, their
// surface and their list part (each through its vtordisp).
uint32_t civ3::ui::city_list_delete(rc::Cpu& c, uint32_t base, uint32_t flags) { return delete_list(c, list_of(c, base), flags); }
CIV3_ADAPTER(city_list_delete, civ3::ui::city_list_delete);
uint32_t civ3::ui::city_list_surface_delete(rc::Cpu& c, uint32_t base, uint32_t flags) {
	const Form form = Form::from_surface(Surface(c, base));
	return delete_list(c, TaggedListBox::from_form(form.adjusted_this()), flags);
}
CIV3_ADAPTER(city_list_surface_delete, civ3::ui::city_list_surface_delete);
uint32_t civ3::ui::city_list_part_delete(rc::Cpu& c, uint32_t base, uint32_t flags) { return delete_list(c, list_of_part(c, base), flags); }
CIV3_ADAPTER(city_list_part_delete, civ3::ui::city_list_part_delete);

// The lists' form slots that are the list box's, by their offsets in the
// form's vtable.
uint32_t civ3::ui::tagged_list_box_slot_18(rc::Cpu& c, uint32_t base) { return civ3::direct<civ3::ui::control_parent_slot_20>(c, box_this(c, base)).addr; }
CIV3_ADAPTER(tagged_list_box_slot_18, civ3::ui::tagged_list_box_slot_18);
uint32_t civ3::ui::tagged_list_box_slot_1c(rc::Cpu& c, uint32_t base, uint32_t attach) {
	return civ3::direct<civ3::ui::control_parent_slot_24>(c, box_this(c, base), attach);
}
CIV3_ADAPTER(tagged_list_box_slot_1c, civ3::ui::tagged_list_box_slot_1c);
uint32_t civ3::ui::tagged_list_box_slot_58(rc::Cpu& c, uint32_t base) { return civ3::direct<civ3::ui::list_box_paint>(c,
	civ3::Form(c, box_this(c, base).addr)); }
CIV3_ADAPTER(tagged_list_box_slot_58, civ3::ui::tagged_list_box_slot_58);
uint32_t civ3::ui::tagged_list_box_slot_64(rc::Cpu& c, uint32_t base, int32_t delta, uint32_t keys, uint32_t position) {
	civ3::direct<civ3::ui::list_box_wheel>(c, box_this(c, base), delta, keys, position);
	return civ3::previous_result(c);
}
CIV3_ADAPTER(tagged_list_box_slot_64, civ3::ui::tagged_list_box_slot_64);
uint32_t civ3::ui::tagged_list_box_slot_6c(rc::Cpu& c, uint32_t base, uint32_t x, uint32_t y) {
	civ3::direct<civ3::ui::list_box_mouse_move>(c, civ3::Form(c, box_this(c, base).addr), static_cast<int32_t>(x),
		static_cast<int32_t>(y));
	return civ3::previous_result(c);
}
CIV3_ADAPTER(tagged_list_box_slot_6c, civ3::ui::tagged_list_box_slot_6c);
uint32_t civ3::ui::tagged_list_box_slot_70(rc::Cpu& c, uint32_t base, uint32_t x, uint32_t y) {
	civ3::direct<civ3::ui::list_box_forget_hover>(c, box_this(c, base), x, y);
	return civ3::previous_result(c);
}
CIV3_ADAPTER(tagged_list_box_slot_70, civ3::ui::tagged_list_box_slot_70);
uint32_t civ3::ui::tagged_list_box_slot_74(rc::Cpu& c, uint32_t base, uint32_t x, uint32_t y) {
	civ3::direct<civ3::ui::list_box_parent_slot_74>(c, box_this(c, base), x, y);
	return civ3::previous_result(c);
}
CIV3_ADAPTER(tagged_list_box_slot_74, civ3::ui::tagged_list_box_slot_74);
uint32_t civ3::ui::tagged_list_box_slot_78(rc::Cpu& c, uint32_t base, uint32_t x, uint32_t y) {
	civ3::direct<civ3::ui::list_box_mouse_down>(c, civ3::Form(c, box_this(c, base).addr), static_cast<int32_t>(x),
		static_cast<int32_t>(y));
	return civ3::previous_result(c);
}
CIV3_ADAPTER(tagged_list_box_slot_78, civ3::ui::tagged_list_box_slot_78);
uint32_t civ3::ui::tagged_list_box_slot_98(rc::Cpu& c, uint32_t base, uint32_t row, uint32_t value) {
	civ3::direct<civ3::ui::list_box_chosen>(c, box_this(c, base), row, value);
	return civ3::previous_result(c);
}
CIV3_ADAPTER(tagged_list_box_slot_98, civ3::ui::tagged_list_box_slot_98);
uint32_t civ3::ui::tagged_list_box_slot_9c(rc::Cpu& c, uint32_t base, uint32_t first, uint32_t second) {
	return civ3::direct<civ3::ui::list_box_notice_98>(c, box_this(c, base), first, second);
}
CIV3_ADAPTER(tagged_list_box_slot_9c, civ3::ui::tagged_list_box_slot_9c);
uint32_t civ3::ui::tagged_list_box_slot_e4(rc::Cpu& c, uint32_t base, uint32_t first, uint32_t second) {
	return civ3::direct<civ3::ui::list_box_form_slot_e8>(c, box_this(c, base), first, second);
}
CIV3_ADAPTER(tagged_list_box_slot_e4, civ3::ui::tagged_list_box_slot_e4);
uint32_t civ3::ui::tagged_list_box_slot_e8(rc::Cpu& c, uint32_t base, int32_t direction, int32_t count) {
	civ3::direct<civ3::ui::list_box_scroll>(c, box_this(c, base), direction, count);
	return civ3::previous_result(c);
}
CIV3_ADAPTER(tagged_list_box_slot_e8, civ3::ui::tagged_list_box_slot_e8);
uint32_t civ3::ui::tagged_list_box_slot_f0(rc::Cpu& c, uint32_t, uint32_t focused) {
	civ3::direct<civ3::engine::engine_noop_argument>(c, focused);
	return civ3::previous_result(c);
}
CIV3_ADAPTER(tagged_list_box_slot_f0, civ3::ui::tagged_list_box_slot_f0);
uint32_t civ3::ui::tagged_list_box_part_attach(rc::Cpu& c, uint32_t base, uint32_t parent, int32_t x, int32_t y, uint32_t flags) {
	return static_cast<uint32_t>(civ3::direct<civ3::ui::list_box_attach>(
	    c, box_part(c, base), parent, x, y, flags));
}
CIV3_ADAPTER(tagged_list_box_part_attach, civ3::ui::tagged_list_box_part_attach);
uint32_t civ3::ui::tagged_list_box_part_paint(rc::Cpu& c, uint32_t base) {
	return civ3::direct<civ3::ui::list_box_paint>(c, civ3::Form(c, box_form(list_of_part(c, base)).addr));
}
CIV3_ADAPTER(tagged_list_box_part_paint, civ3::ui::tagged_list_box_part_paint);

// A key down in a list (its form's slot 0x90): the arrows and the keypad's
// 2, 4, 6 and 8 are its parent's (the parent's key down, with 0 and the
// key), which the list keeps (TaggedListBox::parent); others are not
// taken (0).
uint32_t civ3::ui::tagged_list_box_key_down(rc::Cpu& c, uint32_t base, uint32_t key) {
	const uint32_t parent = list_of(c, base).parent();
	const bool arrow = key >= 0x25 && key <= 0x28;
	const bool keypad = key == 0x62 || key == 0x64 || key == 0x66 || key == 0x68;
	if (!parent || !(arrow || keypad)) return 0;
	return ::civ3::Window(c, parent).key_down(c, 0, static_cast<int32_t>(key));
}
CIV3_ADAPTER(tagged_list_box_key_down, civ3::ui::tagged_list_box_key_down);

// The improvements list's slots of its own: its 0x74 the vector's no-op
// (0x004c1e80, which pops two), its 0x80 the improvement's popup
// (improvements_list_click), its 0x84 the list box's notice of a press.
uint32_t civ3::ui::improvements_list_slot_74(rc::Cpu& c, uint32_t, uint32_t x, uint32_t y) {
	civ3::direct<civ3::game::method_noop_2>(c, x, y);
	return civ3::previous_result(c);
}
CIV3_ADAPTER(improvements_list_slot_74, civ3::ui::improvements_list_slot_74);
uint32_t civ3::ui::improvements_list_slot_80(rc::Cpu& c, uint32_t base, uint32_t x, uint32_t y) {
	return (civ3::direct<civ3::ui::improvements_list_click>(c, Form::of_vtordisp(c, base).addr, x, y), civ3::previous_result(c));
}
CIV3_ADAPTER(improvements_list_slot_80, civ3::ui::improvements_list_slot_80);
uint32_t civ3::ui::improvements_list_slot_84(rc::Cpu& c, uint32_t base, uint32_t x, uint32_t y) {
	return civ3::direct<civ3::ui::list_box_notice_78>(c, box_this(c, base), x, y);
}
CIV3_ADAPTER(improvements_list_slot_84, civ3::ui::improvements_list_slot_84);
