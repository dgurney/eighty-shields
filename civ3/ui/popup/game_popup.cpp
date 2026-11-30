#include "civ3/crt/runtime.h"
#include "civ3/engine/arena.h"
#include "civ3/engine/flc.h"
#include "civ3/engine/snippets.h"
#include "civ3/engine/sprites.h"
#include "civ3/engine/window.h"
#include "civ3/game/city.h"
#include "civ3/game/id_list.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/ui/game_popup.h"
#include "civ3/ui/main_screen.h"
#include "civ3/ui/name_list.h"
#include "civ3/ui/popup.h"
#include "civ3/ui/regions.h"
#include "civ3/engine/state.h"
#include "civ3/game/state.h"
#include "civ3/ui/state.h"
#include "civ3/text.h"

#include <cstdio>

namespace civ3::ui {

void construct_game_popup(GamePopup* self) {
	popup_construct(static_cast<Popup*>(self));
	engine::form_construct(&self->head);
	Form* form = static_cast<Popup*>(self);
	new (form) civ3::GamePopup;
	self->with_advisor = 0;
}

} // namespace civ3::ui

// 0x00425a60
void civ3::Popup::destruct() {
	Popup* popup = this;
	Form* form = popup;
	new (form) civ3::Popup;
	popup->reset_popup();
	ui::table_destruct(&popup->table);
	popup->choices_storage.destruct();
	popup->texts.destruct_base();
	popup->script_button_labels.destruct_base();
	engine::sprite_release(&popup->picture_sprite);
	ui::button_destruct(&popup->cancel_button);
	ui::button_destruct(&popup->ok_button);
	engine::arena_destruct(&popup->choices_arena);
	engine::form_destruct(form);
}

void civ3::GamePopup::destruct() {
	GamePopup* self = this;
	engine::form_destruct(&self->head);
	self->Popup::destruct();
}

namespace civ3::ui {

void destroy_game_popup(GamePopup* self) {
	self->GamePopup::destruct();
}

GamePopup* game_popup_construct(GamePopup* self) {
	construct_game_popup(self);
	return self;
}

} // namespace civ3::ui

void civ3::Popup::delete_instance(uint32_t a0) {
	Popup* self = this;
	uint32_t flags = a0;
	destruct();
	if (flags & 1) crt::operator_delete(self);
}

void civ3::Popup::delete_owned(uint32_t a0) {
	Surface* surface = static_cast<civ3::Surface*>(this);
	uint32_t flags = a0;
	Popup* popup = static_cast<Popup*>(Form::from_surface(surface));
	popup->Popup::destruct();
	if (flags & 1) crt::operator_delete(popup);
}

void civ3::GamePopup::delete_instance(uint32_t a0) {
	GamePopup* self = this;
	uint32_t flags = a0;
	destruct();
	if (flags & 1) crt::operator_delete(self);
}

void civ3::GamePopup::delete_owned(uint32_t a0) {
	Surface* surface = static_cast<civ3::Surface*>(this);
	uint32_t flags = a0;
	GamePopup* popup = static_cast<GamePopup*>(Form::from_surface(surface));
	popup->GamePopup::destruct();
	if (flags & 1) crt::operator_delete(popup);
}

namespace civ3::ui {

uint32_t popup_slot_1ac(uint32_t, uint32_t) { return 0u; }

// "map_center <n>": centers on an explored city matching entered_text[n].
// Unparseable numbers do nothing instead of reading an unset local.
} // namespace civ3::ui

void civ3::GamePopup::center_on_city(const char* number) {
	int32_t n;
	if (std::sscanf(number, "%d", &n) != 1) return;
	const std::string_view wanted = cstr::view(snippet_state::entered_text()[0].data() + static_cast<int32_t>(static_cast<uint32_t>(n) << 12));
	IdList* cities = &the_city_list();
	MainScreen* screen = &the_main_screen();
	for (int32_t id = 0; id <= cities->last; ++id) {
		City* city(static_cast<City*>(cities->object(id)));
		if (!city || city->name.view() != wanted) continue;
		Map* map = &the_map();
		const uint32_t index = (static_cast<uint32_t>(map->width >> 1) * static_cast<uint16_t>(city->y) +
		                        (static_cast<uint16_t>(city->x) >> 1)) & 0xffff;
		Tile* tile = map->tile(static_cast<int32_t>(index));
		const int32_t player_id = player(static_cast<uint32_t>(screen->screen_player))->id;
		if (tile->explored & (1u << (static_cast<uint32_t>(player_id) & 31)))
			screen->center_on(city->x, city->y, 0, 0, 0);
	}
}

