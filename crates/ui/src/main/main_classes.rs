//! The windows' classes of the main screen and its neighbours, each
//! class's original vtables, and the methods called through them, each the
//! function its vtable's slot holds. The classes' identities are their
//! vtable fields; the definitions below are the slots that forward.

use civ3_base::Vtable;
use civ3_engine::regions::WindowId;
use civ3_game::engine::map_renderer::Civ3Painter;

use crate::engine::form::SurfaceAt;
use crate::game::folded_methods::form_poll_network;
use crate::game_menu::MainMenu;
use crate::game_popup::TutorialPopup;
use crate::main_screen::{Console, ConsoleUnit, GameInterface};
use crate::map::map_renderer;
use crate::popup::tutorial_popup::{
	tutorial_popup_close, tutorial_popup_paint, tutorial_popup_part_delete,
};
use crate::screen_statics::TileStatsWindow;
use crate::screens::screen_statics::tutorial_popup_delete;
use crate::state::UiCx;

// GameInterface: game_interface_vtable, 0x0066b570, game_interface_part_vtable, 0x0066b558
impl GameInterface {
	/// `void on_mouse_leave(int32_t, int32_t)`, slot 0x70.
	pub fn on_mouse_leave(cx: &mut UiCx<'_>, id: WindowId) {
		GameInterface::drop_hand_cursor(cx, id);
	}
	/// `uint32_t on_button_clicked(int32_t)`, slot 0xd4.
	pub fn on_button_clicked(cx: &mut UiCx<'_>, id: WindowId, button: i32) -> u32 {
		GameInterface::button_press(cx, id, button);
		0
	}
	/// `void on_mouse_move(uint32_t, uint32_t)`, slot 0x6c.
	pub fn on_mouse_move(cx: &mut UiCx<'_>, id: WindowId, x: u32, y: u32) {
		GameInterface::r#move(cx, id, x as i32, y as i32);
	}
	/// `uint32_t on_left_click(int32_t, int32_t)`, slot 0x74.
	pub fn on_left_click(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) -> u32 {
		GameInterface::left_up(cx, id, x, y);
		0
	}
	/// `uint32_t on_left_down(int32_t, int32_t)`, slot 0x78.
	pub fn on_left_down(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) -> u32 {
		GameInterface::left_down(cx, id, x, y);
		0
	}
	/// `uint32_t on_left_up(int32_t, int32_t)`.
	pub fn on_left_up(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
		GameInterface::handle_left_up(cx, id);
		0
	}
}

// Console: console_vtable, 0x0066b3d8, console_part_vtable, 0x0066b3c4
impl Console {
	/// `uint32_t on_mouse_wheel(int32_t, int32_t, int32_t)`, slot 0x64.
	pub fn on_mouse_wheel(cx: &mut UiCx<'_>, id: WindowId, delta: i32) -> u32 {
		Console::wheel(cx, id, delta);
		0
	}
	/// `void on_key(uint32_t, uint32_t)`.
	pub fn on_key(cx: &mut UiCx<'_>, id: WindowId, key: u32, down: u32) {
		Console::route_key(cx, id, key as i32, down as i32);
	}
	/// `void on_mouse_move(uint32_t, uint32_t)`, slot 0x6c.
	pub fn on_mouse_move(cx: &mut UiCx<'_>, id: WindowId, x: u32, y: u32) {
		Console::r#move(cx, id, x as i32, y as i32);
	}
	/// `uint32_t on_left_click(int32_t, int32_t)`, slot 0x74.
	pub fn on_left_click(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) -> u32 {
		Console::left_up(cx, id, x, y);
		0
	}
	/// `uint32_t on_left_down(int32_t, int32_t)`, slot 0x78.
	pub fn on_left_down(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) -> u32 {
		Console::left_down(cx, id, x, y);
		0
	}
	/// `uint32_t on_left_double_click(int32_t, int32_t)`, slot 0x98.
	pub fn on_left_double_click(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) -> u32 {
		Console::double_click(cx, id, x, y);
		0
	}
	/// `uint32_t on_key_click(uint32_t, int32_t)`, slot 0x8c.
	pub fn on_key_click(cx: &mut UiCx<'_>, id: WindowId, character: u32, key: i32) -> u32 {
		Console::handle_key_click(cx, id, character as i32, key);
		1
	}
	/// `uint32_t on_left_up(int32_t, int32_t)`.
	pub fn on_left_up(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) -> u32 {
		Console::handle_left_up(cx, id, x, y);
		0
	}
	/// `void on_right_click(uint32_t, uint32_t)`.
	pub fn on_right_click(cx: &mut UiCx<'_>, id: WindowId, x: u32, y: u32) {
		Console::handle_right_click(cx, id, x as i32, y as i32);
	}
	/// `void on_right_down(uint32_t, uint32_t)`, slot 0x84.
	pub fn on_right_down() {}
}

// MainMenu: main_menu_vtable, 0x0066dd80, main_menu_part_vtable, 0x0066dd6c
impl MainMenu {
	/// `uint32_t on_key_click(uint32_t, int32_t)`, slot 0x8c.
	pub fn on_key_click(cx: &mut UiCx<'_>, id: WindowId, character: u32, key: i32) -> u32 {
		MainMenu::on_key(cx, id, character, key as u32)
	}
}

// TutorialPopup: tutorial_popup_vtable, 0x0066f910, tutorial_popup_part_vtable, 0x0066f8fc
impl TutorialPopup {
	/// `void delete_instance(uint32_t)`, slot 0x0.
	pub fn delete_instance(cx: &mut UiCx<'_>, id: WindowId, free: bool) {
		tutorial_popup_delete(cx, id, free);
	}
	/// `void on_redraw()`, slot 0x58.
	pub fn on_redraw(cx: &mut UiCx<'_>, id: WindowId) {
		tutorial_popup_paint(cx, id)
	}
	/// `void delete_owned(uint32_t)`.
	pub fn delete_owned(cx: &mut UiCx<'_>, id: WindowId, free: bool) {
		tutorial_popup_part_delete(cx, id, free);
	}
	/// `void on_close()`.
	pub fn on_close(cx: &mut UiCx<'_>, id: WindowId) {
		tutorial_popup_close(cx, id)
	}
}

// TileStatsWindow: tile_stats_window_vtable, 0x0066f5c8, tile_stats_window_part_vtable, 0x0066f5b4
impl TileStatsWindow {
	/// `uint32_t on_modal()`, slot 0x118.
	pub fn on_modal(cx: &mut UiCx<'_>) -> u32 {
		form_poll_network(cx)
	}
	/// `uint32_t on_button_clicked(int32_t)`, slot 0xd4.
	pub fn on_button_clicked(cx: &mut UiCx<'_>, id: WindowId, button: i32) -> u32 {
		TileStatsWindow::command(cx, id, button);
		0
	}
	/// `uint32_t on_left_down(int32_t, int32_t)`, slot 0x78.
	pub fn on_left_down(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) -> u32 {
		TileStatsWindow::click(cx, id, x, y);
		0
	}
	/// `uint32_t on_key_click(uint32_t, int32_t)`, slot 0x8c.
	pub fn on_key_click(cx: &mut UiCx<'_>, id: WindowId, _character: u32, key: i32) -> u32 {
		TileStatsWindow::on_key(cx, id, key as u32)
	}
	/// `void on_right_down(uint32_t, uint32_t)`, slot 0x84.
	pub fn on_right_down(cx: &mut UiCx<'_>, id: WindowId, x: u32, y: u32) {
		TileStatsWindow::click(cx, id, x as i32, y as i32);
	}
}

// console_unit_vtable, 0x0066b548
impl ConsoleUnit {
	/// Its destructor (0x004ee550): its vtable put back and the unit
	/// cleared.
	pub fn destruct(&mut self) {
		self.vtable = civ3_base::vtable!(CONSOLE_UNIT_VTABLE);
		self.current_unit = None;
	}
}

// Civ3Painter: civ3_painter_vtable, 0x0066a508

/// The slots of the game's map's renderer that its vtable holds here, as
/// associated functions of its type: the renderer is the scenario's map's.
pub trait Civ3PainterSlots {
	/// `Vtable surface_class() const`.
	fn surface_class() -> Vtable;
	/// `uint8_t should_draw_clean()`, slot 0x14.
	fn should_draw_clean(cx: &mut UiCx<'_>) -> u8;
	/// `void draw_unit(...)`, slot 0x104: draws nothing.
	fn draw_unit(
		cx: &mut UiCx<'_>,
		player: i32,
		x: i32,
		y: i32,
		surface: SurfaceAt,
		px: i32,
		py: i32,
	);
	/// `void draw_start_location(...)`, slot 0xd8: draws nothing.
	fn draw_start_location(
		cx: &mut UiCx<'_>,
		player: i32,
		surface: SurfaceAt,
		x: i32,
		y: i32,
		px: i32,
		py: i32,
	);
	/// `void draw_text(...)`, slot 0xe0: draws nothing.
	fn draw_text(
		cx: &mut UiCx<'_>,
		player: i32,
		surface: SurfaceAt,
		x: i32,
		y: i32,
		px: i32,
		py: i32,
	);
	/// `void draw_base_terrain_sprite(...)`, slot 0x60.
	#[expect(clippy::too_many_arguments)]
	fn draw_base_terrain_sprite(
		cx: &mut UiCx<'_>,
		file: i32,
		picture: i32,
		surface: SurfaceAt,
		px: i32,
		py: i32,
		neighbours: u32,
		landmark: u32,
	);
	/// `void draw_forest_large_sprite(...)`, slot 0x70.
	fn draw_forest_large_sprite(
		cx: &mut UiCx<'_>,
		kind: i32,
		picture: i32,
		surface: SurfaceAt,
		px: i32,
		py: i32,
		landmark: u32,
	);
	/// `void draw_forest_pine_sprite(...)`, slot 0x74.
	fn draw_forest_pine_sprite(
		cx: &mut UiCx<'_>,
		kind: i32,
		picture: i32,
		surface: SurfaceAt,
		px: i32,
		py: i32,
		landmark: u32,
	);
	/// `void draw_forest_small_sprite(...)`, slot 0x78.
	fn draw_forest_small_sprite(
		cx: &mut UiCx<'_>,
		kind: i32,
		picture: i32,
		surface: SurfaceAt,
		px: i32,
		py: i32,
		landmark: u32,
	);
	/// `void draw_hill_sprite(...)`, slot 0x94.
	fn draw_hill_sprite(
		cx: &mut UiCx<'_>,
		kind: i32,
		corners: i32,
		surface: SurfaceAt,
		px: i32,
		py: i32,
		landmark: u32,
	);
	/// `void draw_mountain_sprite(...)`, slot 0xa8.
	fn draw_mountain_sprite(
		cx: &mut UiCx<'_>,
		kind: i32,
		corners: i32,
		surface: SurfaceAt,
		px: i32,
		py: i32,
		landmark: u32,
	);
	/// `void draw_tufts_and_rocks_desert_sprite(...)`, slot 0xec.
	fn draw_tufts_and_rocks_desert_sprite(
		cx: &mut UiCx<'_>,
		picture: i32,
		surface: SurfaceAt,
		px: i32,
		py: i32,
		landmark: u32,
	);
	/// `void draw_tufts_and_rocks_plains_sprite(...)`, slot 0xfc.
	fn draw_tufts_and_rocks_plains_sprite(
		cx: &mut UiCx<'_>,
		picture: i32,
		surface: SurfaceAt,
		px: i32,
		py: i32,
		landmark: u32,
	);
	/// `void draw_tufts_and_rocks_grassland_sprite(...)`, slot 0xf4.
	fn draw_tufts_and_rocks_grassland_sprite(
		cx: &mut UiCx<'_>,
		picture: i32,
		surface: SurfaceAt,
		px: i32,
		py: i32,
		landmark: u32,
	);
	/// `void draw_tufts_and_rocks_grassland_shield_sprite(...)`, slot 0xf8.
	fn draw_tufts_and_rocks_grassland_shield_sprite(
		cx: &mut UiCx<'_>,
		picture: i32,
		surface: SurfaceAt,
		px: i32,
		py: i32,
		landmark: u32,
	);
}

impl Civ3PainterSlots for Civ3Painter {
	fn surface_class() -> Vtable {
		civ3_base::vtable!(CIV3_PAINTER_VTABLE)
	}
	fn should_draw_clean(cx: &mut UiCx<'_>) -> u8 {
		u8::from(map_renderer::should_draw_clean(cx))
	}
	fn draw_unit(_: &mut UiCx<'_>, _: i32, _: i32, _: i32, _: SurfaceAt, _: i32, _: i32) {}
	fn draw_start_location(_: &mut UiCx<'_>, _: i32, _: SurfaceAt, _: i32, _: i32, _: i32, _: i32) {
	}
	fn draw_text(_: &mut UiCx<'_>, _: i32, _: SurfaceAt, _: i32, _: i32, _: i32, _: i32) {}
	fn draw_base_terrain_sprite(
		cx: &mut UiCx<'_>,
		file: i32,
		picture: i32,
		surface: SurfaceAt,
		px: i32,
		py: i32,
		neighbours: u32,
		landmark: u32,
	) {
		map_renderer::draw_base_terrain_sprite(
			cx,
			file,
			picture,
			surface,
			px,
			py,
			neighbours,
			landmark as u8 != 0,
		);
	}
	fn draw_forest_large_sprite(
		cx: &mut UiCx<'_>,
		kind: i32,
		picture: i32,
		surface: SurfaceAt,
		px: i32,
		py: i32,
		landmark: u32,
	) {
		map_renderer::draw_forest_large_sprite(
			cx,
			kind,
			picture,
			surface,
			px,
			py,
			landmark as u8 != 0,
		);
	}
	fn draw_forest_pine_sprite(
		cx: &mut UiCx<'_>,
		kind: i32,
		picture: i32,
		surface: SurfaceAt,
		px: i32,
		py: i32,
		landmark: u32,
	) {
		map_renderer::draw_forest_pine_sprite(
			cx,
			kind,
			picture,
			surface,
			px,
			py,
			landmark as u8 != 0,
		);
	}
	fn draw_forest_small_sprite(
		cx: &mut UiCx<'_>,
		kind: i32,
		picture: i32,
		surface: SurfaceAt,
		px: i32,
		py: i32,
		landmark: u32,
	) {
		map_renderer::draw_forest_small_sprite(
			cx,
			kind,
			picture,
			surface,
			px,
			py,
			landmark as u8 != 0,
		);
	}
	fn draw_hill_sprite(
		cx: &mut UiCx<'_>,
		kind: i32,
		corners: i32,
		surface: SurfaceAt,
		px: i32,
		py: i32,
		landmark: u32,
	) {
		map_renderer::draw_hill_sprite(cx, kind, corners, surface, px, py, landmark as u8 != 0);
	}
	fn draw_mountain_sprite(
		cx: &mut UiCx<'_>,
		kind: i32,
		corners: i32,
		surface: SurfaceAt,
		px: i32,
		py: i32,
		landmark: u32,
	) {
		map_renderer::draw_mountain_sprite(cx, kind, corners, surface, px, py, landmark as u8 != 0);
	}
	fn draw_tufts_and_rocks_desert_sprite(
		cx: &mut UiCx<'_>,
		picture: i32,
		surface: SurfaceAt,
		px: i32,
		py: i32,
		_landmark: u32,
	) {
		map_renderer::draw_tufts_and_rocks_desert_sprite(cx, picture, surface, px, py);
	}
	fn draw_tufts_and_rocks_plains_sprite(
		cx: &mut UiCx<'_>,
		picture: i32,
		surface: SurfaceAt,
		px: i32,
		py: i32,
		_landmark: u32,
	) {
		map_renderer::draw_tufts_and_rocks_plains_sprite(cx, picture, surface, px, py);
	}
	fn draw_tufts_and_rocks_grassland_sprite(
		cx: &mut UiCx<'_>,
		picture: i32,
		surface: SurfaceAt,
		px: i32,
		py: i32,
		_landmark: u32,
	) {
		map_renderer::draw_tufts_and_rocks_grassland_sprite(cx, picture, surface, px, py);
	}
	fn draw_tufts_and_rocks_grassland_shield_sprite(
		cx: &mut UiCx<'_>,
		picture: i32,
		surface: SurfaceAt,
		px: i32,
		py: i32,
		_landmark: u32,
	) {
		map_renderer::draw_tufts_and_rocks_grassland_shield_sprite(cx, picture, surface, px, py);
	}
}
