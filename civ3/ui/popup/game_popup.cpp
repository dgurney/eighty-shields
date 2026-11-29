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

void construct_game_popup(GamePopup self) {
	popup_construct(self.as<Popup>());
	engine::form_construct(self.head());
	const Form form = self.as<Popup>().form();
	form.window().vtable() = CIV3_VTABLE(popup_vtable);
	form.surface().vtable() = CIV3_VTABLE(popup_part_vtable);
	self.with_advisor() = 0;
}

// 0x00425a60
void popup_destruct(GamePopup self) {
	const Popup popup = self.popup();
	const Form form = popup.form();
	form.window().vtable() = CIV3_VTABLE(popup_base_vtable);
	form.surface().vtable() = CIV3_VTABLE(popup_part_base_vtable);
	popup_reset(popup);
	table_destruct(popup.table());
	popup_choices_destruct(popup.choices_storage());
	name_list_destruct_base(popup.texts());
	name_list_destruct_base(popup.script_button_labels());
	popup.picture_sprite().vtable() = CIV3_VTABLE(sprite_vtable);
	engine::sprite_release(popup.picture_sprite());
	button_destruct(popup.cancel_button());
	button_destruct(popup.ok_button());
	engine::arena_destruct(popup.choices_arena());
	engine::form_destruct(form);
}

void game_popup_destruct(GamePopup self) {
	engine::form_destruct(self.head());
	popup_destruct(self);
}

void destroy_game_popup(GamePopup self) {
	game_popup_destruct(self);
}

GamePopup game_popup_construct(const GamePopup self) {
	construct_game_popup(self);
	return self;
}

GamePopup popup_delete(GamePopup self, uint32_t flags) {
	popup_destruct(self);
	if (flags & 1) crt::operator_delete(self.ptr());
	return self;
}

GamePopup popup_surface_delete(Surface self, uint32_t flags) {
	const GamePopup popup = Form::from_surface(self).as<GamePopup>();
	popup_destruct(popup);
	if (flags & 1) crt::operator_delete(popup.ptr());
	return popup;
}

GamePopup game_popup_delete(GamePopup self, uint32_t flags) {
	game_popup_destruct(self);
	if (flags & 1) crt::operator_delete(self.ptr());
	return self;
}

GamePopup game_popup_surface_delete(Surface self, uint32_t flags) {
	const GamePopup popup = Form::from_surface(self).as<GamePopup>();
	game_popup_destruct(popup);
	if (flags & 1) crt::operator_delete(popup.ptr());
	return popup;
}

uint32_t popup_slot_1ac(uint32_t, uint32_t) { return 0u; }

// "map_center <n>": centers on an explored city matching entered_text[n].
// Unparseable numbers do nothing instead of reading an unset local.
void game_popup_center_on_city(GamePopup, gaddr<const char> number) {
	int32_t n;
	if (std::sscanf(chars(number), "%d", &n) != 1) return;
	const std::string_view wanted = cstr::view(snippet_state::entered_text()[0].data() + static_cast<int32_t>(static_cast<uint32_t>(n) << 12));
	const IdList cities = the_city_list();
	const MainScreen screen = the_main_screen();
	for (int32_t id = 0; id <= cities.last(); ++id) {
		const City city(cities.object(id).as<City>());
		if (!city || city.name().view() != wanted) continue;
		const Map map = the_map();
		const uint32_t index = (static_cast<uint32_t>(map.width().get() >> 1) * static_cast<uint16_t>(city.y().get()) +
		                        (static_cast<uint16_t>(city.x().get()) >> 1)) & 0xffff;
		const Tile tile = map::tile(map, static_cast<int32_t>(index));
		const int32_t player_id = player(static_cast<uint32_t>(screen.screen_player().get())).id();
		if (tile.explored() & (1u << (static_cast<uint32_t>(player_id) & 31)))
			main_screen_center_on(screen, city.x().get(), city.y().get(), 0, 0, 0);
	}
}

} // namespace civ3::ui
