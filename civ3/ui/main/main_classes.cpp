// The windows' classes: each class's identity, its original vtables, and the
// methods called through them, each the function its vtable's slot holds.
#include "civ3/engine/audio.h"
#include "civ3/engine/biq_record_destruct.h"
#include "civ3/engine/dataio.h"
#include "civ3/engine/window.h"
#include "civ3/game/city.h"
#include "civ3/game/folded_methods.h"
#include "civ3/game/game.h"
#include "civ3/game/map.h"
#include "civ3/game/map_generation.h"
#include "civ3/game/map_life.h"
#include "civ3/game/map_placement.h"
#include "civ3/game/map_queries.h"
#include "civ3/game/map_slots.h"
#include "civ3/game/new_game.h"
#include "civ3/game/object_lifetimes.h"
#include "civ3/game/player.h"
#include "civ3/game/scenario_load.h"
#include "civ3/game/score.h"
#include "civ3/game/tutorial.h"
#include "civ3/game/unit.h"
#include "civ3/exe_names.h"
#include "civ3/vtable_traps.h"
#include "civ3/net/session.h"
#include "civ3/ui/advisor_base.h"
#include "civ3/ui/choice_grid.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/diplomacy_window.h"
#include "civ3/ui/game_menu.h"
#include "civ3/ui/game_popup.h"
#include "civ3/ui/main_screen.h"
#include "civ3/engine/map_renderer.h"
#include "civ3/ui/popup.h"
#include "civ3/ui/screen_statics.h"
#include "civ3/ui/tutorial_popup.h"

// MapRenderer: map_renderer_vtable, 0x0066a508
civ3::Vtable civ3::MapRenderer::surface_class() const { return CIV3_VTABLE(map_renderer_vtable); }
uint8_t civ3::MapRenderer::clean_map() { return static_cast<uint8_t>(shows_clean_map()); }
// Slot 65, the tile's layer 0x10000: nothing.
void civ3::MapRenderer::draw_layer_10000(int32_t, int32_t, int32_t, Surface*, int32_t, int32_t) {}
// Slots 54 and 56: nothing.
void civ3::MapRenderer::draw_units(int32_t, Surface*, int32_t, int32_t, int32_t, int32_t) {}
void civ3::MapRenderer::draw_fog(int32_t, Surface*, int32_t, int32_t, int32_t, int32_t) {}
void civ3::MapRenderer::draw_terrain_images(int32_t a0, int32_t a1, Surface* a2, int32_t a3, int32_t a4, uint32_t a5, uint32_t a6) { return terrain_images(a0, a1, a2, a3, a4, a5, (static_cast<uint8_t>(a6) != 0)); }
void civ3::MapRenderer::draw_forests_large(int32_t a0, int32_t a1, Surface* a2, int32_t a3, int32_t a4, uint32_t a5) { return forests_large(a0, a1, a2, a3, a4, (static_cast<uint8_t>(a5) != 0)); }
void civ3::MapRenderer::draw_forests_pines(int32_t a0, int32_t a1, Surface* a2, int32_t a3, int32_t a4, uint32_t a5) { return forests_pines(a0, a1, a2, a3, a4, (static_cast<uint8_t>(a5) != 0)); }
void civ3::MapRenderer::draw_forests_small(int32_t a0, int32_t a1, Surface* a2, int32_t a3, int32_t a4, uint32_t a5) { return forests_small(a0, a1, a2, a3, a4, (static_cast<uint8_t>(a5) != 0)); }
void civ3::MapRenderer::draw_hills(int32_t a0, int32_t a1, Surface* a2, int32_t a3, int32_t a4, uint32_t a5) { return hills(a0, a1, a2, a3, a4, (static_cast<uint8_t>(a5) != 0)); }
void civ3::MapRenderer::draw_mountains_picture(int32_t a0, int32_t a1, Surface* a2, int32_t a3, int32_t a4, uint32_t a5) { return mountains_picture(a0, a1, a2, a3, a4, (static_cast<uint8_t>(a5) != 0)); }
void civ3::MapRenderer::draw_yields_desert(int32_t a0, Surface* a1, int32_t a2, int32_t a3, uint32_t a4) { return yields_desert(a0, a1, a2, a3, static_cast<int32_t>(a4)); }
void civ3::MapRenderer::draw_yields_plains(int32_t a0, Surface* a1, int32_t a2, int32_t a3, uint32_t a4) { return yields_plains(a0, a1, a2, a3, static_cast<int32_t>(a4)); }
void civ3::MapRenderer::draw_yields_grassland(int32_t a0, Surface* a1, int32_t a2, int32_t a3, uint32_t a4) { return yields_grassland(a0, a1, a2, a3, static_cast<int32_t>(a4)); }
void civ3::MapRenderer::draw_yields_shield_grassland(int32_t a0, Surface* a1, int32_t a2, int32_t a3, uint32_t a4) { return yields_shield_grassland(a0, a1, a2, a3, static_cast<int32_t>(a4)); }

// GameMenu: game_menu_vtable, 0x0066dd80, game_menu_part_vtable, 0x0066dd6c
civ3::Vtable civ3::ui::GameMenu::class_vtable() const { return CIV3_VTABLE(game_menu_vtable); }
civ3::Vtable civ3::ui::GameMenu::surface_class() const { return CIV3_VTABLE(game_menu_part_vtable); }
uint32_t civ3::ui::GameMenu::key_down(uint32_t a0, int32_t a1) { return on_key(a0, static_cast<uint32_t>(a1)); }

// TutorialPopup: tutorial_popup_vtable, 0x0066f910, tutorial_popup_part_vtable, 0x0066f8fc
civ3::Vtable civ3::TutorialPopup::class_vtable() const { return CIV3_VTABLE(tutorial_popup_vtable); }
civ3::Vtable civ3::TutorialPopup::surface_class() const { return CIV3_VTABLE(tutorial_popup_part_vtable); }
void civ3::TutorialPopup::delete_instance(uint32_t a0) { civ3::ui::tutorial_popup_delete(this, a0); }
void civ3::TutorialPopup::paint() { return civ3::ui::tutorial_popup_paint(static_cast<civ3::Popup*>(this)); }
void civ3::TutorialPopup::delete_owned(uint32_t a0) { civ3::ui::tutorial_popup_part_delete(static_cast<civ3::Surface*>(this), a0); }
void civ3::TutorialPopup::reset_contents() { return civ3::ui::tutorial_popup_close(static_cast<civ3::Window*>(this)); }

// MainGui: main_gui_vtable, 0x0066b570, main_gui_part_vtable, 0x0066b558
civ3::Vtable civ3::MainGui::class_vtable() const { return CIV3_VTABLE(main_gui_vtable); }
civ3::Vtable civ3::MainGui::surface_class() const { return CIV3_VTABLE(main_gui_part_vtable); }
void civ3::MainGui::input_leave(int32_t a0, int32_t a1) { return drop_hand_cursor(static_cast<uint32_t>(a0), static_cast<uint32_t>(a1)); }
uint32_t civ3::MainGui::invoke_button(int32_t a0) { button_press(a0); return 0; }
void civ3::MainGui::mouse_move(uint32_t a0, uint32_t a1) { return move(static_cast<int32_t>(a0), static_cast<int32_t>(a1)); }
uint32_t civ3::MainGui::left_button_up(int32_t a0, int32_t a1) { left_up(a0, a1); return 0; }
uint32_t civ3::MainGui::left_button_down(int32_t a0, int32_t a1) { left_down(a0, a1); return 0; }
uint32_t civ3::MainGui::left_released(int32_t a0, int32_t a1) { on_left_released(a0, a1); return 0; }

// MainScreen: main_screen_vtable, 0x0066b3d8, main_screen_part_vtable, 0x0066b3c4
civ3::Vtable civ3::MainScreen::class_vtable() const { return CIV3_VTABLE(main_screen_vtable); }
civ3::Vtable civ3::MainScreen::surface_class() const { return CIV3_VTABLE(main_screen_part_vtable); }
uint32_t civ3::MainScreen::input_wheel(int32_t a0, int32_t a1, int32_t a2) { wheel(a0, a1, a2); return 0; }
void civ3::MainScreen::input_key(uint32_t a0, uint32_t a1) { return route_key(static_cast<int32_t>(a0), static_cast<int32_t>(a1)); }
void civ3::MainScreen::mouse_move(uint32_t a0, uint32_t a1) { return move(static_cast<int32_t>(a0), static_cast<int32_t>(a1)); }
uint32_t civ3::MainScreen::left_button_up(int32_t a0, int32_t a1) { left_up(a0, a1); return 0; }
uint32_t civ3::MainScreen::left_button_down(int32_t a0, int32_t a1) { left_down(a0, a1); return 0; }
uint32_t civ3::MainScreen::left_double_click(int32_t a0, int32_t a1) { double_click(a0, a1); return 0; }
uint32_t civ3::MainScreen::key_down(uint32_t a0, int32_t a1) { return static_cast<uint32_t>(on_key(static_cast<int32_t>(a0), a1)); }
uint32_t civ3::MainScreen::left_released(int32_t a0, int32_t a1) { on_left_released(a0, a1); return 0; }
void civ3::MainScreen::right_up(uint32_t a0, uint32_t a1) { return on_right_up(static_cast<int32_t>(a0), static_cast<int32_t>(a1)); }
void civ3::MainScreen::right_down(uint32_t a0, uint32_t a1) { civ3::ui::engine_noop_2(static_cast<const void*>(this), a0, a1); }

// TileInfo: tile_info_vtable, 0x0066f5c8, tile_info_part_vtable, 0x0066f5b4
civ3::Vtable civ3::ui::TileInfo::class_vtable() const { return CIV3_VTABLE(tile_info_vtable); }
civ3::Vtable civ3::ui::TileInfo::surface_class() const { return CIV3_VTABLE(tile_info_part_vtable); }
uint32_t civ3::ui::TileInfo::is_running_modal() { return civ3::game::form_poll_network(); }
uint32_t civ3::ui::TileInfo::invoke_button(int32_t a0) { return command(a0); }
uint32_t civ3::ui::TileInfo::left_button_down(int32_t a0, int32_t a1) { click(a0, a1); return 0; }
uint32_t civ3::ui::TileInfo::key_down(uint32_t a0, int32_t a1) { return on_key(a0, static_cast<uint32_t>(a1)); }
void civ3::ui::TileInfo::right_down(uint32_t a0, uint32_t a1) { click(static_cast<int32_t>(a0), static_cast<int32_t>(a1)); }

// current_unit_holder_vtable, 0x0066b548
civ3::Vtable civ3::CurrentUnitHolder::class_vtable() const { return CIV3_VTABLE(current_unit_holder_vtable); }
// Its scalar deleting destructor, slot 0 of its vtable: its destructor, then
// operator delete where bit 0 of the flags is set.
void civ3::CurrentUnitHolder::delete_with(uint32_t flags) {
	CurrentUnitHolder* self = this;
	self->~CurrentUnitHolder();
	if (flags & 1) crt::operator_delete(self);
}
