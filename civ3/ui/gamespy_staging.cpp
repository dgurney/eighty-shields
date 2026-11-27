// GameSpy's staging room's object (civ3/include/civ3/ui/gamespy_staging.h).

#include "platform/lifetime.h"
#include "civ3/crt/host.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/native/edit_field.h"
#include "civ3/ui/native/picker.h"
#include "civ3/ui/native/scroll_bar_input.h"
#include "civ3/engine/native/form.h"
#include "civ3/engine/native/sprites.h"
#include "civ3/engine/native/timer.h"
#include "civ3/guest/code.h"
#include "civ3/ui/gamespy_staging.h"

#include "civ3/crt/runtime.h"
#include "civ3/guest/override.h"
#include "civ3/ui/game_popup.h"

namespace civ3::ui {

namespace {

// A scroll bar's destructor as the room inlines it: its vtables, its reset,
// its buttons (the second's members' and base's, then the first's own
// destructor, or its members' and base's too) and its form.
template <Inline first> void destruct_scroll_bar(ScrollBar bar) {
	bar.form().window().vtable() = CIV3_VTABLE(scroll_bar_vtable);
	bar.form().surface().vtable() = CIV3_VTABLE(scroll_bar_part_vtable);
	civ3::ui::scroll_bar_reset(bar);
	destruct_popup_button<Inline::once>(bar.last());
	destruct_popup_button<first>(bar.first());
	civ3::engine::form_destruct(bar.as<civ3::Form>());
}

} // namespace

GamespyPicker gamespy_picker_construct(GamespyPicker self) {
	civ3::ui::picker_construct(self.as<civ3::Picker>());
	self.picker().vtable() = CIV3_VTABLE(gamespy_picker_vtable);
	self.unknown_34bc() = 0;
	return self;
}

void gamespy_picker_destruct(GamespyPicker self) {
	self.picker().vtable() = CIV3_VTABLE(gamespy_picker_vtable);
	self.unknown_34bc() = 0;
	civ3::ui::picker_destruct(self.as<civ3::Picker>());
}

GamespyStaging gamespy_staging_construct(GamespyStaging self) {
	civ3::engine::form_construct(self.as<civ3::Form>());
	button_construct(self.button());
	civ3::engine::sprite_construct(self.sprite_c48());
	const auto sprite_groups = std::array{self.sprites_c74()[0].ptr(), self.sprites_cf8()[0].ptr(), self.sprites_d7c()[0].ptr()};
	for (const gaddr<Sprite> sprites : sprite_groups)
		crt::eh_vector_constructor_iterator(sprites, Sprite::size, 3, ::civ3::code_of<&::civ3::engine::sprite_construct>(), ::civ3::code_of<&::civ3::engine::sprite_destruct>());
	civ3::engine::sprite_construct(self.sprite_e00());
	crt::eh_vector_constructor_iterator(self.pickers()[0].ptr(), GamespyPicker::size, 2, ::civ3::code_of<&::civ3::ui::gamespy_picker_construct>(), ::civ3::code_of<&::civ3::ui::gamespy_picker_destruct>());
	civ3::ui::text_field_construct(self.chat_text());
	civ3::ui::scroll_bar_construct(self.scroll_bar());
	crt::eh_vector_constructor_iterator(self.buttons()[0].ptr(), Button::size, 8, ::civ3::code_of<&::civ3::ui::button_construct>(), ::civ3::code_of<&::civ3::ui::button_destruct>());
	self.form().window().vtable() = CIV3_VTABLE(gamespy_staging_vtable);
	self.form().surface().vtable() = CIV3_VTABLE(gamespy_staging_surface_vtable);
	return self;
}

void gamespy_staging_destruct(GamespyStaging self) {
	self.form().window().vtable() = CIV3_VTABLE(gamespy_staging_vtable);
	self.form().surface().vtable() = CIV3_VTABLE(gamespy_staging_surface_vtable);
	crt::eh_vector_destructor_iterator(self.buttons()[0].ptr(), Button::size, 8, ::civ3::code_of<&::civ3::ui::button_destruct>());
	destruct_scroll_bar<Inline::once>(self.scroll_bar());
	// The chat's field, inlined: its vtables, its text, its caret's timer, its
	// scroll bar (inlined too) and its form.
	const TextField field = self.chat_text();
	const Form form = field.as<Form>();
	form.window().vtable() = CIV3_VTABLE(edit_field_vtable);
	form.surface().vtable() = CIV3_VTABLE(edit_field_surface_vtable);
	civ3::ui::text_field_destroy(field);
	civ3::engine::timer_destruct(field.blink_timer());
	destruct_scroll_bar<Inline::none>(field.scroll_bar());
	civ3::engine::form_destruct(field.as<civ3::Form>());
	crt::eh_vector_destructor_iterator(self.pickers()[0].ptr(), GamespyPicker::size, 2, ::civ3::code_of<&::civ3::ui::gamespy_picker_destruct>());
	self.sprite_e00().vtable() = CIV3_VTABLE(sprite_vtable);
	civ3::engine::sprite_release(self.sprite_e00());
	const auto sprite_groups = std::array{self.sprites_d7c()[0].ptr(), self.sprites_cf8()[0].ptr(), self.sprites_c74()[0].ptr()};
	for (const gaddr<Sprite> sprites : sprite_groups)
		crt::eh_vector_destructor_iterator(sprites, Sprite::size, 3, ::civ3::code_of<&::civ3::engine::sprite_destruct>());
	self.sprite_c48().vtable() = CIV3_VTABLE(sprite_vtable);
	civ3::engine::sprite_release(self.sprite_c48());
	destruct_popup_button<Inline::once>(self.button());
	civ3::engine::form_destruct(self.as<civ3::Form>());
}

GamespyStaging gamespy_staging_delete(GamespyStaging self, int32_t flags) {
	gamespy_staging_destruct(self);
	if (flags & 1) crt::operator_delete(self.ptr());
	return self;
}

GamespyStaging gamespy_staging_delete_from_surface(Surface surface, int32_t flags) {
	return gamespy_staging_delete(Form::from_surface(surface).as<GamespyStaging>(), flags);
}

int32_t gamespy_staging_static_initialize() {
	gamespy_staging_construct(::civ3::the_gamespy_staging());
	return platform::lifetime::on_exit(&civ3::ui::gamespy_staging_static_destroy);
}

void gamespy_staging_static_destroy() {
	gamespy_staging_destruct(::civ3::the_gamespy_staging());
}

} // namespace civ3::ui

