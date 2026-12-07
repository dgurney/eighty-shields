//! The windows' classes of the main screen and its neighbours, each
//! class's original vtables, and the methods called through them, each the
//! function its vtable's slot holds. The classes' identities are their
//! vtable fields; the definitions below are the slots that forward.

use civ3_base::Vtable;
use civ3_engine::regions::WindowId;
use civ3_game::engine::map_renderer::MapRenderer;

use crate::controls::choice_grid_input::engine_noop_2;
use crate::engine::form::SurfaceAt;
use crate::game::folded_methods::form_poll_network;
use crate::game_menu::GameMenu;
use crate::game_popup::TutorialPopup;
use crate::main_screen::{CurrentUnitHolder, MainGui, MainScreen};
use crate::map::map_renderer;
use crate::popup::tutorial_popup::{
	tutorial_popup_close, tutorial_popup_paint, tutorial_popup_part_delete,
};
use crate::screen_statics::TileInfo;
use crate::screens::screen_statics::tutorial_popup_delete;
use crate::state::UiCx;

// MainGui: main_gui_vtable, 0x0066b570, main_gui_part_vtable, 0x0066b558
impl MainGui {
	/// `void input_leave(int32_t, int32_t)`, slot 0x70.
	pub fn input_leave(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32) {
		MainGui::drop_hand_cursor(cx, id, a0 as u32, a1 as u32);
	}
	/// `uint32_t invoke_button(int32_t)`, slot 0xd4.
	pub fn invoke_button(cx: &mut UiCx<'_>, id: WindowId, a0: i32) -> u32 {
		MainGui::button_press(cx, id, a0);
		0
	}
	/// `void mouse_move(uint32_t, uint32_t)`, slot 0x6c.
	pub fn mouse_move(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: u32) {
		MainGui::r#move(cx, id, a0 as i32, a1 as i32);
	}
	/// `uint32_t left_button_up(int32_t, int32_t)`, slot 0x74.
	pub fn left_button_up(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32) -> u32 {
		MainGui::left_up(cx, id, a0, a1);
		0
	}
	/// `uint32_t left_button_down(int32_t, int32_t)`, slot 0x78.
	pub fn left_button_down(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32) -> u32 {
		MainGui::left_down(cx, id, a0, a1);
		0
	}
	/// `uint32_t left_released(int32_t, int32_t)`.
	pub fn left_released(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32) -> u32 {
		MainGui::on_left_released(cx, id, a0, a1);
		0
	}
}

// MainScreen: main_screen_vtable, 0x0066b3d8, main_screen_part_vtable, 0x0066b3c4
impl MainScreen {
	/// `uint32_t input_wheel(int32_t, int32_t, int32_t)`, slot 0x64.
	pub fn input_wheel(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32, a2: i32) -> u32 {
		MainScreen::wheel(cx, id, a0, a1, a2);
		0
	}
	/// `void input_key(uint32_t, uint32_t)`.
	pub fn input_key(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: u32) {
		MainScreen::route_key(cx, id, a0 as i32, a1 as i32);
	}
	/// `void mouse_move(uint32_t, uint32_t)`, slot 0x6c.
	pub fn mouse_move(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: u32) {
		MainScreen::r#move(cx, id, a0 as i32, a1 as i32);
	}
	/// `uint32_t left_button_up(int32_t, int32_t)`, slot 0x74.
	pub fn left_button_up(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32) -> u32 {
		MainScreen::left_up(cx, id, a0, a1);
		0
	}
	/// `uint32_t left_button_down(int32_t, int32_t)`, slot 0x78.
	pub fn left_button_down(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32) -> u32 {
		MainScreen::left_down(cx, id, a0, a1);
		0
	}
	/// `uint32_t left_double_click(int32_t, int32_t)`, slot 0x98.
	pub fn left_double_click(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32) -> u32 {
		MainScreen::double_click(cx, id, a0, a1);
		0
	}
	/// `uint32_t key_down(uint32_t, int32_t)`, slot 0x8c.
	pub fn key_down(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: i32) -> u32 {
		MainScreen::on_key(cx, id, a0 as i32, a1) as u32
	}
	/// `uint32_t left_released(int32_t, int32_t)`.
	pub fn left_released(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32) -> u32 {
		MainScreen::on_left_released(cx, id, a0, a1);
		0
	}
	/// `void right_up(uint32_t, uint32_t)`.
	pub fn right_up(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: u32) {
		MainScreen::on_right_up(cx, id, a0 as i32, a1 as i32);
	}
	/// `void right_down(uint32_t, uint32_t)`, slot 0x84.
	pub fn right_down(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: u32) {
		engine_noop_2(civ3_engine::timer::Word::Window(id), a0, a1);
	}
}

// GameMenu: game_menu_vtable, 0x0066dd80, game_menu_part_vtable, 0x0066dd6c
impl GameMenu {
	/// `uint32_t key_down(uint32_t, int32_t)`, slot 0x8c.
	pub fn key_down(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: i32) -> u32 {
		GameMenu::on_key(cx, id, a0, a1 as u32)
	}
}

// TutorialPopup: tutorial_popup_vtable, 0x0066f910, tutorial_popup_part_vtable, 0x0066f8fc
impl TutorialPopup {
	/// `void delete_instance(uint32_t)`, slot 0x0.
	pub fn delete_instance(cx: &mut UiCx<'_>, id: WindowId, flags: u32) {
		tutorial_popup_delete(cx, id, flags);
	}
	/// `void paint()`, slot 0x58.
	pub fn paint(cx: &mut UiCx<'_>, id: WindowId) {
		tutorial_popup_paint(cx, id)
	}
	/// `void delete_owned(uint32_t)`.
	pub fn delete_owned(cx: &mut UiCx<'_>, id: WindowId, flags: u32) {
		tutorial_popup_part_delete(cx, id, flags);
	}
	/// `void reset_contents()`.
	pub fn reset_contents(cx: &mut UiCx<'_>, id: WindowId) {
		tutorial_popup_close(cx, id)
	}
}

// TileInfo: tile_info_vtable, 0x0066f5c8, tile_info_part_vtable, 0x0066f5b4
impl TileInfo {
	/// `uint32_t is_running_modal()`, slot 0x118.
	pub fn is_running_modal(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
		form_poll_network(cx)
	}
	/// `uint32_t invoke_button(int32_t)`, slot 0xd4.
	pub fn invoke_button(cx: &mut UiCx<'_>, id: WindowId, a0: i32) -> u32 {
		TileInfo::command(cx, id, a0)
	}
	/// `uint32_t left_button_down(int32_t, int32_t)`, slot 0x78.
	pub fn left_button_down(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32) -> u32 {
		TileInfo::click(cx, id, a0, a1);
		0
	}
	/// `uint32_t key_down(uint32_t, int32_t)`, slot 0x8c.
	pub fn key_down(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: i32) -> u32 {
		TileInfo::on_key(cx, id, a0, a1 as u32)
	}
	/// `void right_down(uint32_t, uint32_t)`, slot 0x84.
	pub fn right_down(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: u32) {
		TileInfo::click(cx, id, a0 as i32, a1 as i32);
	}
}

// current_unit_holder_vtable, 0x0066b548
impl CurrentUnitHolder {
	/// Its destructor (0x004ee550): its vtable put back and the unit
	/// cleared.
	pub fn destruct(&mut self) {
		self.vtable = civ3_base::vtable!(CURRENT_UNIT_HOLDER_VTABLE);
		self.current_unit = None;
	}

	/// Its scalar deleting destructor, slot 0 of its vtable: its
	/// destructor, then operator delete where bit 0 of the flags is set.
	/// The one holder is the main screen's, held by value, whose storage
	/// goes with the screen's; nothing deletes it on its own.
	pub fn delete_with(&mut self, flags: u32) {
		self.destruct();
	}
}

// MapRenderer: map_renderer_vtable, 0x0066a508

/// The slots of the game's map's renderer that its vtable holds here, as
/// associated functions of its type: the renderer is the scenario's map's.
pub trait MapRendererSlots {
	/// `Vtable surface_class() const`.
	fn surface_class() -> Vtable;
	/// `uint8_t clean_map()`, slot 0x14.
	fn clean_map(cx: &mut UiCx<'_>) -> u8;
	/// `void draw_layer_10000(...)`, slot 0x104: draws nothing.
	fn draw_layer_10000(
		cx: &mut UiCx<'_>,
		a0: i32,
		a1: i32,
		a2: i32,
		a3: SurfaceAt,
		a4: i32,
		a5: i32,
	);
	/// `void draw_units(...)`, slot 0xd8: draws nothing.
	fn draw_units(cx: &mut UiCx<'_>, a0: i32, a1: SurfaceAt, a2: i32, a3: i32, a4: i32, a5: i32);
	/// `void draw_fog(...)`, slot 0xe0: draws nothing.
	fn draw_fog(cx: &mut UiCx<'_>, a0: i32, a1: SurfaceAt, a2: i32, a3: i32, a4: i32, a5: i32);
	/// `void draw_terrain_images(...)`, slot 0x60.
	fn draw_terrain_images(
		cx: &mut UiCx<'_>,
		a0: i32,
		a1: i32,
		a2: SurfaceAt,
		a3: i32,
		a4: i32,
		a5: u32,
		a6: u32,
	);
	/// `void draw_forests_large(...)`, slot 0x70.
	fn draw_forests_large(
		cx: &mut UiCx<'_>,
		a0: i32,
		a1: i32,
		a2: SurfaceAt,
		a3: i32,
		a4: i32,
		a5: u32,
	);
	/// `void draw_forests_pines(...)`, slot 0x74.
	fn draw_forests_pines(
		cx: &mut UiCx<'_>,
		a0: i32,
		a1: i32,
		a2: SurfaceAt,
		a3: i32,
		a4: i32,
		a5: u32,
	);
	/// `void draw_forests_small(...)`, slot 0x78.
	fn draw_forests_small(
		cx: &mut UiCx<'_>,
		a0: i32,
		a1: i32,
		a2: SurfaceAt,
		a3: i32,
		a4: i32,
		a5: u32,
	);
	/// `void draw_hills(...)`, slot 0x94.
	fn draw_hills(cx: &mut UiCx<'_>, a0: i32, a1: i32, a2: SurfaceAt, a3: i32, a4: i32, a5: u32);
	/// `void draw_mountains_picture(...)`, slot 0xa8.
	fn draw_mountains_picture(
		cx: &mut UiCx<'_>,
		a0: i32,
		a1: i32,
		a2: SurfaceAt,
		a3: i32,
		a4: i32,
		a5: u32,
	);
	/// `void draw_yields_desert(...)`, slot 0xec.
	fn draw_yields_desert(cx: &mut UiCx<'_>, a0: i32, a1: SurfaceAt, a2: i32, a3: i32, a4: u32);
	/// `void draw_yields_plains(...)`, slot 0xfc.
	fn draw_yields_plains(cx: &mut UiCx<'_>, a0: i32, a1: SurfaceAt, a2: i32, a3: i32, a4: u32);
	/// `void draw_yields_grassland(...)`, slot 0xf4.
	fn draw_yields_grassland(cx: &mut UiCx<'_>, a0: i32, a1: SurfaceAt, a2: i32, a3: i32, a4: u32);
	/// `void draw_yields_shield_grassland(...)`, slot 0xf8.
	fn draw_yields_shield_grassland(
		cx: &mut UiCx<'_>,
		a0: i32,
		a1: SurfaceAt,
		a2: i32,
		a3: i32,
		a4: u32,
	);
}

impl MapRendererSlots for MapRenderer {
	fn surface_class() -> Vtable {
		civ3_base::vtable!(MAP_RENDERER_VTABLE)
	}
	fn clean_map(cx: &mut UiCx<'_>) -> u8 {
		u8::from(map_renderer::shows_clean_map(cx))
	}
	fn draw_layer_10000(_: &mut UiCx<'_>, _: i32, _: i32, _: i32, _: SurfaceAt, _: i32, _: i32) {}
	fn draw_units(_: &mut UiCx<'_>, _: i32, _: SurfaceAt, _: i32, _: i32, _: i32, _: i32) {}
	fn draw_fog(_: &mut UiCx<'_>, _: i32, _: SurfaceAt, _: i32, _: i32, _: i32, _: i32) {}
	fn draw_terrain_images(
		cx: &mut UiCx<'_>,
		a0: i32,
		a1: i32,
		a2: SurfaceAt,
		a3: i32,
		a4: i32,
		a5: u32,
		a6: u32,
	) {
		map_renderer::terrain_images(cx, a0, a1, a2, a3, a4, a5, a6 as u8 != 0);
	}
	fn draw_forests_large(
		cx: &mut UiCx<'_>,
		a0: i32,
		a1: i32,
		a2: SurfaceAt,
		a3: i32,
		a4: i32,
		a5: u32,
	) {
		map_renderer::forests_large(cx, a0, a1, a2, a3, a4, a5 as u8 != 0);
	}
	fn draw_forests_pines(
		cx: &mut UiCx<'_>,
		a0: i32,
		a1: i32,
		a2: SurfaceAt,
		a3: i32,
		a4: i32,
		a5: u32,
	) {
		map_renderer::forests_pines(cx, a0, a1, a2, a3, a4, a5 as u8 != 0);
	}
	fn draw_forests_small(
		cx: &mut UiCx<'_>,
		a0: i32,
		a1: i32,
		a2: SurfaceAt,
		a3: i32,
		a4: i32,
		a5: u32,
	) {
		map_renderer::forests_small(cx, a0, a1, a2, a3, a4, a5 as u8 != 0);
	}
	fn draw_hills(cx: &mut UiCx<'_>, a0: i32, a1: i32, a2: SurfaceAt, a3: i32, a4: i32, a5: u32) {
		map_renderer::hills(cx, a0, a1, a2, a3, a4, a5 as u8 != 0);
	}
	fn draw_mountains_picture(
		cx: &mut UiCx<'_>,
		a0: i32,
		a1: i32,
		a2: SurfaceAt,
		a3: i32,
		a4: i32,
		a5: u32,
	) {
		map_renderer::mountains_picture(cx, a0, a1, a2, a3, a4, a5 as u8 != 0);
	}
	fn draw_yields_desert(cx: &mut UiCx<'_>, a0: i32, a1: SurfaceAt, a2: i32, a3: i32, a4: u32) {
		map_renderer::yields_desert(cx, a0, a1, a2, a3, a4 as i32);
	}
	fn draw_yields_plains(cx: &mut UiCx<'_>, a0: i32, a1: SurfaceAt, a2: i32, a3: i32, a4: u32) {
		map_renderer::yields_plains(cx, a0, a1, a2, a3, a4 as i32);
	}
	fn draw_yields_grassland(cx: &mut UiCx<'_>, a0: i32, a1: SurfaceAt, a2: i32, a3: i32, a4: u32) {
		map_renderer::yields_grassland(cx, a0, a1, a2, a3, a4 as i32);
	}
	fn draw_yields_shield_grassland(
		cx: &mut UiCx<'_>,
		a0: i32,
		a1: SurfaceAt,
		a2: i32,
		a3: i32,
		a4: u32,
	) {
		map_renderer::yields_shield_grassland(cx, a0, a1, a2, a3, a4 as i32);
	}
}
