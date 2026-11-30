#include "platform/lifetime.h"
#include "civ3/crt/host.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/edit_field.h"
#include "civ3/ui/picker.h"
#include "civ3/ui/scroll_bar.h"
#include "civ3/engine/window.h"
#include "civ3/engine/sprites.h"
#include "civ3/engine/timer.h"
#include "civ3/guest/code.h"
#include "civ3/ui/gamespy_staging.h"

#include "civ3/crt/runtime.h"
#include "civ3/guest/override.h"
#include "civ3/ui/screen_lifetimes.h"
#include "civ3/ui/state.h"

namespace civ3::ui {

GamespyPicker* gamespy_picker_construct(GamespyPicker* self) {
	civ3::ui::picker_construct(civ3::cast<civ3::Picker*>(self));
	new (self) GamespyPicker;
	self->unknown_34bc = 0;
	return self;
}

void gamespy_picker_destruct(GamespyPicker* self) {
	self->unknown_34bc = 0;
	civ3::ui::picker_destruct(civ3::cast<civ3::Picker*>(self));
}

GamespyStaging* gamespy_staging_construct(GamespyStaging* self) {
	civ3::engine::form_construct(static_cast<civ3::Form*>(self));
	button_construct(&self->button);
	civ3::engine::sprite_construct(&self->sprite_c48);
	const auto sprite_groups = std::array{&self->sprites_c74[0], &self->sprites_cf8[0], &self->sprites_d7c[0]};
	for (Sprite* sprites : sprite_groups)
		crt::eh_vector_constructor_iterator(sprites, Sprite::size, 3, ::civ3::code_of<&::civ3::engine::sprite_construct>(), ::civ3::code_of<&::civ3::engine::sprite_destruct>());
	civ3::engine::sprite_construct(&self->sprite_e00);
	crt::eh_vector_constructor_iterator(&self->pickers[0], GamespyPicker::size, 2, ::civ3::code_of<&::civ3::ui::gamespy_picker_construct>(), ::civ3::code_of<&::civ3::ui::gamespy_picker_destruct>());
	civ3::ui::text_field_construct(self->chat_text());
	civ3::ui::scroll_bar_construct(self->scroll_bar());
	crt::eh_vector_constructor_iterator(&self->buttons[0], Button::size, 8, ::civ3::code_of<&::civ3::ui::button_construct>(), ::civ3::code_of<&::civ3::ui::button_destruct>());
	new (self) civ3::GamespyStaging;
	return self;
}

void gamespy_staging_destruct(GamespyStaging* self) {
	new (self) civ3::GamespyStaging;
	crt::eh_vector_destructor_iterator(&self->buttons[0], Button::size, 8, ::civ3::code_of<&::civ3::ui::button_destruct>());
	destruct_scroll_bar(self->scroll_bar());
	TextField* field = self->chat_text();
	Form* form = static_cast<Form*>(field);
	new (form) civ3::TextField;
	civ3::ui::text_field_destroy(field);
	civ3::engine::timer_destruct(&field->blink_timer);
	destruct_scroll_bar(&field->scroll_bar);
	civ3::engine::form_destruct(static_cast<civ3::Form*>(field));
	crt::eh_vector_destructor_iterator(&self->pickers[0], GamespyPicker::size, 2, ::civ3::code_of<&::civ3::ui::gamespy_picker_destruct>());
	civ3::engine::sprite_release(&self->sprite_e00);
	const auto sprite_groups = std::array{&self->sprites_d7c[0], &self->sprites_cf8[0], &self->sprites_c74[0]};
	for (Sprite* sprites : sprite_groups)
		crt::eh_vector_destructor_iterator(sprites, Sprite::size, 3, ::civ3::code_of<&::civ3::engine::sprite_destruct>());
	civ3::engine::sprite_release(&self->sprite_c48);
	button_destruct(&self->button);
	civ3::engine::form_destruct(static_cast<civ3::Form*>(self));
}

GamespyStaging* gamespy_staging_delete(GamespyStaging* self, int32_t flags) {
	gamespy_staging_destruct(self);
	if (flags & 1) crt::operator_delete(self);
	return self;
}

GamespyStaging* gamespy_staging_delete_from_surface(Surface* surface, int32_t flags) {
	return gamespy_staging_delete(static_cast<GamespyStaging*>(Form::from_surface(surface)), flags);
}

int32_t gamespy_staging_static_initialize() {
	gamespy_staging_construct(&::civ3::the_gamespy_staging());
	return platform::lifetime::on_exit(&civ3::ui::gamespy_staging_static_destroy);
}

void gamespy_staging_static_destroy() {
	gamespy_staging_destruct(&::civ3::the_gamespy_staging());
}

} // namespace civ3::ui

