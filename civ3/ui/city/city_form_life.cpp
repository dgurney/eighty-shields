// The city screen's life (civ3/include/civ3/ui/city_form.h): the global's
// static constructor and the destructor it gives atexit, the constructor
// and destructor of the form and its members, the deleting destructors of
// its classes, and the thunks of its vtables' slots.
//
// The constructor and the destructor omit the original's exception state:
// guest exceptions are never dispatched, so the unwind funclets never run.

#include "platform/lifetime.h"
#include "civ3/game/folded_methods.h"
#include "civ3/crt/host.h"
#include "civ3/engine/audio.h"
#include "civ3/engine/drawing.h"
#include "civ3/ui/list_box.h"
#include "civ3/ui/main_screen.h"
#include "civ3/engine/animation.h"
#include "civ3/engine/window.h"
#include "civ3/engine/sprites.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/scroll_bar.h"
#include "civ3/net/multiplayer.h"
#include "civ3/ui/city_form.h"
#include "civ3/net/poll.h"
#include "civ3/crt/runtime.h"
#include "civ3/guest/override.h"
#include "civ3/ui/list_part.h"
#include "civ3/game/state.h"
#include "civ3/ui/state.h"

#include <array>
#include <span>

namespace civ3::ui {

namespace {

// The arrays of sprites in the form, as the constructor makes them and the
// destructor ends them, in the constructor's order. The original makes the
// previous, next, City View and close buttons' pictures as one array of 12.
std::array<std::span<Sprite>, 8> sprite_arrays(CityForm* f) {
	return {f->hurry_pictures, f->governor_pictures, f->draft_pictures, f->production_pictures, f->icons, f->large_icons,
	        f->resources_pictures, std::span<Sprite>(f->previous_pictures, 12)};
}

// The sprites of their own after the arrays, in the constructor's order.
std::array<Sprite*, 8> bar_sprites(CityForm* f) {
	return {&f->bottom_bar, &f->bottom_alpha, &f->top_bar, &f->top_alpha, &f->queue_box, &f->queue_bar, &f->sprite_6664, &f->sprite_6690};
}

// The buttons, in the constructor's order: the production's first, of its
// own class.
std::array<Button*, 9> buttons(CityForm* f) {
	return {&f->production_button, &f->city_view_button, &f->close_button,  &f->next_button,     &f->previous_button,
	        &f->hurry_button,      &f->draft_button,     &f->governor_button, &f->resources_button};
}

// A list made: its class, the city screen's list or one derived from it,
// through which its virtual bases are found; its virtual bases (its form
// and its list part), the tagged list box without them, then its class
// again over them.
template <class List> void construct_list(List* list) {
	new (list) List;
	civ3::engine::form_construct(list->box()->window());
	list_part_construct(list->box()->base());
	tagged_list_box_construct(list, 0u);
	new (list) List;
}

// A list ended: the tagged list box's destructor, which takes its form,
// then its list part's and its form's.
void destruct_list(TaggedListBox* list) {
	tagged_list_box_destruct(list->box()->window());
	list_part_destruct(list->box()->base());
	civ3::engine::form_destruct(list->box()->window());
}

} // namespace

// A button's destructor, inlined: the button's own vtables put back over a
// derived class's, then its members' and its base's.
void destruct_button(Button* button) {
	new (button) civ3::Button;
	civ3::engine::button_destruct_members(button);
	static_cast<civ3::Button*>(static_cast<civ3::Control*>(button))->base_destruct();
}

namespace {

// A sprite's destructor, inlined: the sprite's own vtable put back, then
// its release.
void destruct_sprite(Sprite* sprite) {
	civ3::engine::sprite_release(sprite);
}

// An array of new[]'s deleting destructor (its slot 0) and its flags of an
// array freed.
constexpr uint32_t delete_array = 3;

} // namespace

CityForm* city_form_construct(CityForm* self) {
	civ3::engine::form_construct(static_cast<civ3::Form*>(self));
	for (Button* b : buttons(self)) {
		button_construct(b);
		if (b == &self->production_button) {
			new (b) civ3::CityProductionButton;
		}
	}
	civ3::engine::sprite_construct(&self->background);
	const auto arrays = sprite_arrays(self);
	const auto sprites = [&](std::span<Sprite> a) {
		crt::eh_vector_constructor_iterator(a.data(), Sprite::size, static_cast<int32_t>(a.size()), &civ3::engine::sprite_construct, &civ3::engine::sprite_destruct);
	};
	for (uint32_t k = 0; k < 4; ++k) sprites(arrays[k]);
	civ3::engine::sprite_construct(&self->citizens_head);
	civ3::engine::surface_construct(&self->surface_59cc);
	sprites(arrays[4]);
	sprites(arrays[5]);
	civ3::engine::sprite_construct(&self->sprite_6180);
	sprites(arrays[6]);
	sprites(arrays[7]);
	for (Sprite* s : bar_sprites(self)) civ3::engine::sprite_construct(s);
	civ3::ui::scroll_bar_construct(&self->units_scroll_bar);
	construct_list(&self->production_list);
	construct_list(&self->queue_list);
	construct_list(&self->improvements_list);
	civ3::engine::form_construct(&self->queue_window);
	civ3::engine::animation_construct(&self->unit_animation.value);
	civ3::engine::sprite_construct(&self->queue_base);
	new (self) civ3::CityForm;
	self->city = 0;
	self->unknown_19c4 = 0;
	self->list_shown = 0;
	self->queue_shown = 0;
	self->adding_to_queue = 0;
	self->is_open = 0;
	self->tip_shown = 0;
	self->hover_citizen = -1;
	self->citizens_due = 0;
	self->line_copy = 0;
	self->opener = 0;
	self->improvement_icons_small = nullptr;
	self->improvement_icons_large = nullptr;
	self->luxury_icons = nullptr;
	for (uint32_t k = 0; k < 19; ++k) self->section_labels[k] = 0;
	for (uint32_t k = 0; k < 3; ++k) self->city_name_texts[k] = 0;
	for (uint32_t k = 0; k < 2; ++k) self->culture_texts[k] = 0;
	for (uint32_t k = 0; k < 3; ++k) self->queue_texts[k] = 0;
	for (uint32_t k = 0; k < 5; ++k) self->garrison_texts[k] = 0;
	// The paths it read its art from last: none yet.
	for (uint32_t k = 0; k < 20; ++k) self->paths[k][0] = 0;
	return self;
}

} // namespace civ3::ui

void civ3::CityForm::destruct() {
	CityForm* self = this;
	// Its texts of Text\labels.txt, each a block of the heap, and the copy
	// of a line.
	const auto free_text = [&](auto& text) {
		if (void* const block = text) {
			crt::operator_delete(block);
			text = nullptr;
		}
	};
	for (uint32_t k = 0; k < 19; ++k) free_text(self->section_labels[k]);
	for (uint32_t k = 0; k < 3; ++k) free_text(self->city_name_texts[k]);
	for (uint32_t k = 0; k < 2; ++k) free_text(self->culture_texts[k]);
	for (uint32_t k = 0; k < 3; ++k) free_text(self->queue_texts[k]);
	for (uint32_t k = 0; k < 5; ++k) free_text(self->garrison_texts[k]);
	free_text(self->line_copy);
	// Its arrays of sprites of new[], by their deleting destructors.
	for (Sprite** icons : {&self->improvement_icons_small, &self->improvement_icons_large, &self->luxury_icons}) {
		if (Sprite* array = *icons) {
			array->delete_with(ui::delete_array);
			*icons = nullptr;
		}
	}
	ui::destruct_sprite(&self->queue_base);
	civ3::engine::animation_destruct(&self->unit_animation.value);
	civ3::engine::form_destruct(&self->queue_window);
	ui::destruct_list(&self->improvements_list);
	ui::destruct_list(&self->queue_list);
	ui::destruct_list(&self->production_list);
	// The scroll bar's destructor, which the original inlines but for its
	// first button's.
	ScrollBar* units = &self->units_scroll_bar;
	new (units) civ3::ScrollBar;
	units->reset_bar();
	ui::destruct_button(&units->last);
	civ3::ui::button_destruct(&units->first);
	civ3::engine::form_destruct(static_cast<civ3::Form*>(units));
	const auto bars = ui::bar_sprites(self);
	for (size_t k = bars.size(); k-- > 0;) ui::destruct_sprite(bars[k]);
	const auto arrays = ui::sprite_arrays(self);
	const auto sprites = [&](std::span<Sprite> a) {
		crt::eh_vector_destructor_iterator(a.data(), Sprite::size, static_cast<int32_t>(a.size()), &civ3::engine::sprite_destruct);
	};
	sprites(arrays[7]);
	sprites(arrays[6]);
	ui::destruct_sprite(&self->sprite_6180);
	sprites(arrays[5]);
	sprites(arrays[4]);
	civ3::engine::surface_destruct(&self->surface_59cc);
	ui::destruct_sprite(&self->citizens_head);
	for (int32_t k = 4; k-- > 0;) sprites(arrays[k]);
	ui::destruct_sprite(&self->background);
	const auto all = ui::buttons(self);
	for (size_t k = all.size(); k-- > 0;) ui::destruct_button(all[k]);
	civ3::engine::form_destruct(static_cast<civ3::Form*>(self));
}

void civ3::CityForm::delete_instance(uint32_t flags) {
	CityForm* self = this;
	destruct();
	if (flags & 1) crt::operator_delete(self);
}

namespace {

using civ3::Form;
using civ3::ListBox;
using civ3::TaggedListBox;

// A list's form base's slots enter with `this` its form, past its
// vtordisp; its list part's (TaggedListBox::part_at) and its surface's
// slots reach the tagged list box from theirs.
TaggedListBox* list_of(Form* base) {
	return TaggedListBox::from_form(base);
}
TaggedListBox* list_of_part(civ3::ListBoxBase* base) {
	return TaggedListBox::from_part(base);
}
// The `this` that the list box's own methods of its form take: where a list
// box's own class has its form (ListBox::form_at from the box), 0x10 bytes
// before the tagged list box's form.
Form* box_form(TaggedListBox* list) { return list->box()->window(); }
Form* box_this(Form* base) { return box_form(list_of(base)); }
// The same of its list part's slots: where a list box's own class has its
// list part (ListBox::base_at from the box).
civ3::ListBoxBase* box_part(civ3::ListBoxBase* base) { return list_of_part(base)->box()->base(); }

// A list of the screen's deleted, `this` its form: the tagged list box's
// destructor, then its list part's and its form's, then the list freed
// with `flags`' 1 (the original's 0x00426ed0, which its three thunks jump
// to).
TaggedListBox* delete_list(TaggedListBox* list, uint32_t flags) {
	civ3::ui::tagged_list_box_destruct(list->box()->window());
	civ3::ui::list_part_destruct(list->box()->base());
	civ3::engine::form_destruct(list->box()->window());
	if (flags & 1) civ3::crt::operator_delete(list);
	return list;
}

} // namespace

// The global's static constructor, entry 0x0068000c of the C runtime's
// table of initialisers, and the destructor it gives atexit.
uint32_t civ3::ui::city_form_static_initialize() {
	civ3::ui::city_form_construct(&civ3::the_city_form());
	return platform::lifetime::on_exit(&civ3::ui::city_form_static_destroy);
}
void civ3::ui::city_form_static_destroy() {
	civ3::the_city_form().destruct();
	return;
}
// The deleting destructors of the screen's surface (its second vtable's
// slot 0) and its production button's, from the button's window and its
// surface. The button's destructor is the button's own (button_destruct),
// of which the original calls a copy, 0x00416800.
void civ3::CityForm::delete_owned(uint32_t flags) {
	Surface* surface = static_cast<civ3::Surface*>(this);
	static_cast<civ3::CityForm*>(Form::from_surface(surface))->CityForm::delete_instance(flags);
}
void civ3::CityProductionButton::delete_instance(uint32_t flags) {
	Button* self = static_cast<civ3::Button*>(this);
	civ3::ui::destruct_button(self);
	if (flags & 1) civ3::crt::operator_delete(self);
}
void civ3::CityProductionButton::delete_owned(uint32_t flags) {
	Surface* surface = static_cast<civ3::Surface*>(this);
	static_cast<CityProductionButton*>(Form::from_surface(surface))->CityProductionButton::delete_instance(flags);
}
// The scroll bar's deleting destructors, from its window and its surface.
void civ3::ScrollBar::delete_instance(uint32_t a0) {
	ScrollBar* self = this;
	uint32_t flags = a0;
	civ3::ui::scroll_bar_destruct(self);
	if (flags & 1) civ3::crt::operator_delete(self);
}
void civ3::ScrollBar::delete_owned(uint32_t a0) {
	Surface* surface = static_cast<civ3::Surface*>(this);
	static_cast<ScrollBar*>(Form::from_surface(surface))->ScrollBar::delete_instance(a0);
}
// The screen's poll (its vtable's slot 0x118): the network's messages
// handled, then, in a network game, the screen closed where it shows
// another's city and the player cannot work it (the debug bits' 4, which
// a network game clears), or shows none while open. It returns 1.
uint32_t civ3::CityForm::is_running_modal() {
	civ3::CityForm* self = this;
	civ3::net::poll();
if (!civ3::net::is_multiplayer()) return 1;
	if (self->city) {
		if (static_cast<civ3::City*>(self->city)->owner == static_cast<uint32_t>(civ3::the_main_screen().screen_player)) return 1;
		if (civ3::net::is_multiplayer()) return 1;
		civ3::Game* game = &civ3::the_game();
		if (civ3::net::is_multiplayer()) game->debug_bits &= ~0x0cu;
		if ((game->debug_bits & 4) != 4) return 1;
	}
	if (self->is_open) close_screen();
	return 1;
}
// The deleting destructors of the screen's lists, from their form, their
// surface and their list part (each through its vtordisp).
void civ3::CityList::delete_instance(uint32_t flags) {
	Form* base = static_cast<civ3::Form*>(this);
	delete_list(list_of(base), flags);
}
void civ3::CityList::delete_owned(uint32_t flags) {
	Surface* base = static_cast<civ3::Surface*>(this);
	Form* form = Form::from_surface(base);
	delete_list(TaggedListBox::from_form(form), flags);
}
civ3::TaggedListBox* civ3::CityList::part_delete(uint32_t flags) {
	civ3::ListBoxBase* base = this;
	return delete_list(list_of_part(base), flags);
}
// The lists' form slots that are the list box's, by their offsets in the
// form's vtable.
civ3::ScrollBar* civ3::ui::tagged_list_box_slot_18(Form* base) { return static_cast<civ3::Control*>(box_this(base))->parent_slot_20(); }
uint32_t civ3::ui::tagged_list_box_slot_1c(Form* base, uint32_t attach) {
	return static_cast<civ3::Control*>(box_this(base))->parent_slot_24(attach);
}
uint32_t civ3::ui::tagged_list_box_slot_58(Form* base) { return civ3::ui::list_box_paint(box_this(base)); }
uint32_t civ3::ui::tagged_list_box_slot_64(Form* base, int32_t delta, uint32_t keys, uint32_t position) {
	civ3::ui::list_box_wheel(box_this(base), delta, keys, position);
	return 0u;
}
uint32_t civ3::ui::tagged_list_box_slot_6c(Form* base, uint32_t x, uint32_t y) {
	civ3::ui::list_box_mouse_move(box_this(base), static_cast<int32_t>(x), static_cast<int32_t>(y));
	return 0u;
}
uint32_t civ3::ui::tagged_list_box_slot_70(Form* base, uint32_t x, uint32_t y) {
	civ3::ui::list_box_forget_hover(box_this(base), x, y);
	return 0u;
}
uint32_t civ3::ui::tagged_list_box_slot_74(Form* base, uint32_t x, uint32_t y) {
	civ3::ui::list_box_parent_slot_74(box_this(base), x, y);
	return 0u;
}
uint32_t civ3::ui::tagged_list_box_slot_78(Form* base, uint32_t x, uint32_t y) {
	civ3::ui::list_box_mouse_down(box_this(base), static_cast<int32_t>(x), static_cast<int32_t>(y));
	return 0u;
}
uint32_t civ3::ui::tagged_list_box_slot_98(Form* base, uint32_t row, uint32_t value) {
	civ3::ui::list_box_chosen(box_this(base), row, value);
	return 0u;
}
uint32_t civ3::ui::tagged_list_box_slot_9c(Form* base, uint32_t first, uint32_t second) {
	return civ3::ui::list_box_notice_98(box_this(base), first, second);
}
uint32_t civ3::ui::tagged_list_box_slot_e4(Form* base, uint32_t first, uint32_t second) {
	return civ3::ui::list_box_form_slot_e8(box_this(base), first, second);
}
uint32_t civ3::ui::tagged_list_box_slot_e8(Form* base, int32_t direction, int32_t count) {
	civ3::ui::list_box_scroll(box_this(base), direction, count);
	return 0u;
}
uint32_t civ3::ui::tagged_list_box_slot_f0(Form*, uint32_t focused) {
	civ3::engine::engine_noop_argument(focused);
	return 0u;
}
uint32_t civ3::ui::tagged_list_box_part_attach(civ3::ListBoxBase* base, civ3::Window* parent, int32_t x, int32_t y, uint32_t flags) {
	return static_cast<uint32_t>(civ3::ui::list_box_attach(box_part(base), parent, x, y, flags));
}
uint32_t civ3::ui::tagged_list_box_part_paint(civ3::ListBoxBase* base) {
	return civ3::ui::list_box_paint(box_form(list_of_part(base)));
}
// A key down in a list (its form's slot 0x90): the arrows and the keypad's
// 2, 4, 6 and 8 are its parent's (the parent's key down, with 0 and the
// key), which the list keeps (TaggedListBox::parent); others are not
// taken (0).
uint32_t civ3::ui::tagged_list_box_key_down(Form* base, uint32_t key) {
	::civ3::Window* parent = static_cast<::civ3::Window*>(list_of(base)->parent);
	const bool arrow = key >= 0x25 && key <= 0x28;
	const bool keypad = key == 0x62 || key == 0x64 || key == 0x66 || key == 0x68;
	if (!parent || !(arrow || keypad)) return 0;
	return parent->key_down(0, static_cast<int32_t>(key));
}
// The improvements list's slots of its own: its 0x74 the vector's no-op
// (0x004c1e80, which pops two), its 0x80 the improvement's popup
// (improvements_list_click), its 0x84 the list box's notice of a press.
uint32_t civ3::ui::improvements_list_slot_74(Form*, uint32_t x, uint32_t y) {
	civ3::game::method_noop_2(x, y);
	return 0u;
}
uint32_t civ3::ui::improvements_list_slot_80(Form* base, uint32_t x, uint32_t y) {
	return (civ3::ui::improvements_list_click(base, x, y), 0u);
}
uint32_t civ3::ui::improvements_list_slot_84(Form* base, uint32_t x, uint32_t y) {
	return civ3::ui::list_box_notice_78(box_this(base), x, y);
}
