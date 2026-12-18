//! A unit's drawing on the map, its picture, its marks and its rectangle
//! on the screen.

use civ3_engine::animation::Animation;
use civ3_engine::flc::{Civ3PaletteRef, Sprite};
use civ3_engine::pcx::BufferOwner;
use civ3_engine::regions::UiRect;
use civ3_engine::state::EngineState;
use civ3_game::biq::unit_type::UnitPrototype;
use civ3_game::game::Game;
use civ3_game::player::Leader;
use civ3_game::state::{GameState, find_unit};
use civ3_game::unit::{Unit, UnitRef};

use crate::animator_state::ConsoleRender;
use crate::engine::form::SurfaceAt;
use crate::engine::graphics::animation::AnimationPalette;
use crate::main_screen::Console;
use crate::map::map_renderer::{
	debug_bits, tile_height, tile_width, with_engine_sprite, with_explosion_palette,
};
use crate::map::map_view::tile_has_city;
use crate::map::unit_strength::unit_draw_health_bar;
use crate::state::UiCx;

/// The debug bit that shows everything (as `crate::map::map_renderer`'s).
const REVEAL_ALL: u32 = 0x08;

/// The first 16 colours (0x30 bytes) at `colours` copied into the next
/// `times - 1` groups of 16 after them, as the original's calls of memcpy
/// (0x0064aa50) do.
fn repeat_colours(colours: &mut [u8; 0xc0], times: i32) {
	for k in 1..times {
		colours.copy_within(0..0x30, (0x30 * k as u32) as usize);
	}
}

/// The owner's colour scheme's first 16 colours, from its scheme's
/// palette's jgl palette (none without one), and zeros after them.
fn scheme_colours(gs: &GameState, es: &EngineState, player: i32) -> [u8; 0xc0] {
	let mut colours = [0u8; 0xc0];
	let scheme = civ3_game::state::player(gs, player as u32).colour;
	if let Some(own) = es.unit_art.palettes[scheme as u32 as usize]
		&& let Some(jgl) = es.palettes[own].jgl_palette
	{
		es.jgl_state.palettes[jgl].get_entries(&mut colours, 0, 0x10);
	}
	colours
}

/// `count` of `colours` set from the palette's entry 0x40, its jgl palette
/// made first where it has none.
fn set_army_colours(
	es: &mut EngineState,
	palette: Civ3PaletteRef,
	colours: &[u8; 0xc0],
	count: u32,
) {
	if es.palettes[palette].jgl_palette.is_none() {
		civ3_engine::flc::Civ3Palette::init(es, palette);
	}
	let jgl = es.palettes[palette]
		.jgl_palette
		.expect("a palette made has its jgl palette");
	es.jgl_state.palettes[jgl].set_entries(colours, 0x40, count);
}

/// Whether the unit's tile has a city, by its index as the original
/// inlines tile_at's.
fn on_city(gs: &GameState, unit_ref: UnitRef) -> bool {
	let unit = &gs.units[unit_ref];
	tile_has_city(gs, unit.x, unit.y)
}

/// The oval under a unit at (x, y), in `owner`'s colour, scaled by the
/// map's zoom.
fn draw_oval(cx: &mut UiCx<'_>, surface: SurfaceAt, owner: i32, x: i32, y: i32) {
	let zoomed = cx.gs.scenario.map_zoomed != 0;
	// The oval's scale's and its last arguments, pushed before its colour
	// is asked.
	let s = if zoomed {
		cx.ui.unit_oval_zoomed_out_sprite
	} else {
		cx.ui.unit_oval_sprite
	};
	let (w, h) = (cx.es.sprites[s].width, cx.es.sprites[s].height);
	let colour = Leader::color(&mut cx.rules(), owner);
	with_engine_sprite(cx, s, surface, |calls, sprite, target| {
		if !zoomed {
			sprite.draw_mono_scaled(
				calls,
				Some(target),
				(x - (w >> 1)) as u32,
				(y - (h >> 1)) as u32,
				colour,
				1,
				1,
				1,
				None,
			);
		} else {
			sprite.draw_mono_scaled(
				calls,
				Some(target),
				(x - (w >> 2)) as u32,
				(y - (h >> 2)) as u32,
				colour,
				1,
				1,
				2,
				None,
			);
		}
	});
}

/// The unit's frame (its animation's first player's sprite) drawn blended
/// onto `surface` at (x, y) less half its size, with the main screen's
/// under it where that has its key colour, in `palette`; a quarter of its
/// size zoomed out. Its size asked anew for each half.
fn draw_frame(
	cx: &mut UiCx<'_>,
	unit: UnitRef,
	surface: SurfaceAt,
	x: i32,
	y: i32,
	palette: Civ3PaletteRef,
) {
	let zoomed = cx.gs.scenario.map_zoomed != 0;
	let screen = SurfaceAt::Form(cx.ui.console.id);
	let animation = &mut cx.gs.units[unit].animation;
	if animation.player.current_sprite().is_none() {
		civ3_core::log::fatal(format_args!("a drawn unit's player has no FLC"));
	}
	let mut sprite = std::mem::take(&mut animation.player.sprite);
	draw_blended(cx, &mut sprite, screen, surface, (x, y), zoomed, palette);
	cx.gs.units[unit].animation.player.sprite = sprite;
}

/// `sprite` drawn blended onto `onto` with `under` under it, at (x, y) less
/// half its size (a quarter of it, scaled by a half, zoomed out), with the
/// explosions' shade tables.
pub(crate) fn draw_blended(
	cx: &mut UiCx<'_>,
	sprite: &mut Sprite,
	under: SurfaceAt,
	onto: SurfaceAt,
	(x, y): (i32, i32),
	zoomed: bool,
	palette: Civ3PaletteRef,
) {
	let (h, w) = (sprite.height, sprite.width);
	with_explosion_palette(cx, |cx, shades| {
		let mut draw = |es: &mut EngineState,
		                background: &civ3_engine::pcx::Buffer,
		                destination: &civ3_engine::pcx::Buffer| {
			if !zoomed {
				sprite.draw_civ3_units(
					es,
					Some(background),
					Some(destination),
					(x - w / 2) as u32,
					(y - h / 2) as u32,
					shades,
					Some(palette),
				);
			} else {
				sprite.draw_civ3_units_scaled(
					es,
					Some(background),
					Some(destination),
					(x - w / 4) as u32,
					(y - h / 4) as u32,
					1,
					1,
					2,
					shades,
					Some(palette),
				);
			}
		};
		if under == onto {
			cx.with_surface(onto, |calls, s| {
				let copy = s.clone();
				draw(calls.es(), &copy, s);
			});
		} else {
			cx.with_surfaces(under, onto, |calls, background, destination| {
				draw(calls.es(), background, destination)
			});
		}
	});
}

/// The unit's rectangle on the screen (0x005cbc30), its screen_rect: its
/// picture at its animation's place less the view's (dx, dy), halved
/// zoomed out; an army's a little aside, a unit in an army whose move is
/// animated (Unit::moving) at the army's place; joined with its tile where
/// it is the selected unit, the preference 0x800 is set or it is in an
/// army, with the strip of its marker beside it, with the unit it was
/// drawn over (its animation's 0x12c bit 0, taken off) and with its army's
/// top defender's.
pub fn unit_dirty_rect(cx: &mut UiCx<'_>, unit: UnitRef, dx: i32, dy: i32) -> UiRect {
	let gs = &*cx.gs;
	let container = gs.units[unit].container;
	let army =
		find_unit(gs, container).filter(|&a| Unit::has_ability(gs, a, UnitPrototype::ARMY as i32));
	let zoomed = gs.scenario.map_zoomed != 0;
	let is_army = Unit::has_ability(gs, unit, UnitPrototype::ARMY as i32);
	let top_defender = gs.units[unit].army_top_defender;
	let animation = &gs.units[unit].animation;
	let (mut x, mut y) = (animation.status.current_x, animation.status.current_y);
	if is_army && top_defender != -1 {
		x += if zoomed { 20 } else { 40 };
		if animation.status.current_animation == 3 && animation.status.current_direction == 2 {
			y += if zoomed { -10 } else { -20 };
		}
	} else if let Some(army) = army
		&& gs.units[army].moving != 0
	{
		x = gs.units[army].animation.status.current_x;
		y = gs.units[army].animation.status.current_y;
	}
	if zoomed {
		x /= 2;
		y /= 2;
	}
	x -= dx;
	y -= dy;
	let animation = &mut cx.gs.units[unit].animation;
	let sprite = if animation.holds_art != 0 {
		animation.player.current_sprite()
	} else {
		None
	}
	.expect("a drawn unit holds its art");
	let left = sprite.origin_x - sprite.width / 2 + x;
	let top = sprite.origin_y - sprite.height / 2 + y;
	let mut rect = UiRect {
		left,
		top,
		right: left + sprite.trimmed_width,
		bottom: top + sprite.trimmed_height,
	};
	// A tile's width or height, asked of the map anew each time.
	let (w, h) = (tile_width(cx.gs), tile_height(cx.gs));
	let current = cx
		.ui
		.windows
		.part::<Console>(cx.ui.console.id)
		.current_unit_holder
		.current_unit;
	if current == Some(unit)
		|| cx.gs.game.preferences & Game::SHOW_TEAM_COLOR_DISC != 0
		|| army.is_some()
	{
		let tile_rect = UiRect {
			left: x - w / 2,
			top: y - h / 2,
			right: x - w / 2 + w,
			bottom: y - h / 2 + h,
		};
		rect = rect.united(tile_rect);
	}
	let left = x - w / 4 + 4;
	let top = y - h / 2 - 0x17;
	let marker_rect = UiRect {
		left,
		top,
		right: left + 2,
		bottom: top + 0x28,
	};
	rect = rect.united(marker_rect);
	cx.gs.units[unit].screen_rect = [rect.left, rect.top, rect.right, rect.bottom];
	if cx.gs.units[unit].animation.redraw_underlying_unit & 1 != 0 {
		cx.gs.units[unit].animation.redraw_underlying_unit &= !1;
		let (ux, uy) = (cx.gs.units[unit].x, cx.gs.units[unit].y);
		let id = cx.ui.console.id;
		if let Some(other) = Console::unit_at(cx, id, ux, uy, Some(unit)) {
			let theirs = unit_dirty_rect(cx, other, dx, dy);
			rect = rect.united(theirs);
			cx.gs.units[unit].screen_rect = [rect.left, rect.top, rect.right, rect.bottom];
		}
	}
	let r#type = cx.gs.units[unit].r#type;
	let type_is_army = civ3_game::state::scenario::unit_type(cx.gs, r#type)
		.has_ability(UnitPrototype::ARMY as i32);
	let top_defender = cx.gs.units[unit].army_top_defender;
	if type_is_army
		&& top_defender != -1
		&& let Some(top) = find_unit(cx.gs, top_defender)
	{
		let theirs = unit_dirty_rect(cx, top, dx, dy);
		rect = rect.united(theirs);
		cx.gs.units[unit].screen_rect = [rect.left, rect.top, rect.right, rect.bottom];
	}
	rect
}

/// The unit drawn on `surface` less the view's (dx, dy) (0x005cbf50): in
/// its owner's colours (or in none's, to another player, for a hidden
/// nationality's unit), an army's with its owner's colours in the
/// palette's 0x40 to 0x7f and, with a top defender, as unit_draw_army
/// draws it; none of a unit that escorts others moving with it, nor one
/// that the screen's player does not see, nor (but where the preferences
/// say) one on a city's tile that is not the selected unit, unless it is
/// fighting (kinds 3 to 6). Under it an oval in its owner's colour off a
/// city where the preferences say; the selected unit's marker and, for one
/// that can found a city, the new city's tiles; over it the health bar,
/// with its stack's lines where `stack` asks for them.
pub fn unit_draw(
	cx: &mut UiCx<'_>,
	unit_ref: UnitRef,
	surface: SurfaceAt,
	dx: i32,
	dy: i32,
	stack: bool,
) {
	if debug_bits(cx.gs) & 1 == 1 && cx.gs.scenario.map.renderer.clean_map_layers & 0x10000 != 0 {
		return;
	}
	let id = cx.ui.console.id;
	let (screen_player, current, in_battle) = {
		let console = cx.ui.windows.part::<Console>(id);
		(
			console.screen_player,
			console.current_unit_holder.current_unit,
			console.render.battle_shown & 1 != 0,
		)
	};
	let has = |gs: &GameState, ability: u32| Unit::has_ability(gs, unit_ref, ability as i32);
	let owner = if debug_bits(cx.gs) & REVEAL_ALL != REVEAL_ALL
		&& has(cx.gs, UnitPrototype::HIDDEN_NATIONALITY)
		&& screen_player != -1
		&& screen_player != 0
		&& screen_player != cx.gs.units[unit_ref].owner
	{
		0
	} else {
		cx.gs.units[unit_ref].owner
	};
	let unit = &cx.gs.units[unit_ref];
	if unit.stack_move != 0
		&& unit.protectors.any_valid()
		&& !(in_battle
			&& (unit.in_battle_animation != 0 || unit.animating_action != 0 || unit.moving != 0))
	{
		return;
	}
	let palette = Animation::player_palette(cx.gs, cx.es, &cx.gs.units[unit_ref].animation, owner);
	if has(cx.gs, UnitPrototype::ARMY) {
		// The owner's own colours, the first 16, four times over in the
		// palette's 0x40 to 0x7f.
		let mut colours = scheme_colours(cx.gs, cx.es, cx.gs.units[unit_ref].owner);
		repeat_colours(&mut colours, 4);
		set_army_colours(cx.es, palette, &colours, 0x40);
		if cx.gs.units[unit_ref].army_top_defender != -1 {
			unit_draw_army(cx, unit_ref, surface, dx, dy, palette, stack);
			return;
		}
	}
	let zoomed = cx.gs.scenario.map_zoomed != 0;
	let animation = &cx.gs.units[unit_ref].animation;
	let (mut x, mut y) = (animation.status.current_x, animation.status.current_y);
	if zoomed {
		x /= 2;
		y /= 2;
	}
	y -= dy;
	x -= dx;
	if !Unit::is_visible_to(cx.gs, unit_ref, screen_player, 1)
		&& debug_bits(cx.gs) & REVEAL_ALL != REVEAL_ALL
	{
		return;
	}
	if cx.gs.game.preferences & Game::SHOW_UNITS_OVER_CITIES == 0
		&& on_city(cx.gs, unit_ref)
		&& current != Some(unit_ref)
		&& cx.gs.units[unit_ref].in_battle_animation == 0
	{
		let animation = &cx.gs.units[unit_ref].animation;
		if animation.holds_art == 0 || !(3..=6).contains(&animation.status.current_animation) {
			return;
		}
	}
	if cx.gs.game.preferences & Game::SHOW_TEAM_COLOR_DISC != 0 && !on_city(cx.gs, unit_ref) {
		draw_oval(cx, surface, owner, x, y);
	}
	if current == Some(unit_ref) {
		ConsoleRender::draw_cursor(cx, x, y);
		if civ3_game::unit::Unit::can_perform_action(
			&mut cx.rules(),
			unit_ref,
			UnitPrototype::BUILD_CITY_ACTION,
		) && cx.gs.units[unit_ref].animation.status.current_animation == 1
		{
			Console::draw_city_radius_lines(cx, id);
		}
	}
	// Its frame, drawn blended onto `surface`, with the screen's under it
	// where that has its key colour.
	draw_frame(cx, unit_ref, surface, x, y, palette);
	// Hide the stack lines during movement and battle animations.
	let unit = &cx.gs.units[unit_ref];
	let framed = stack && unit.moving == 0 && unit.in_battle_animation == 0;
	let across = tile_width(cx.gs) >> 2;
	let down = tile_height(cx.gs) >> 1;
	unit_draw_health_bar(cx, unit_ref, surface, x - across, y - down, framed);
}

/// An army drawn with its top defender (0x005cc430), which unit_draw hands
/// it with the army's palette: the defender at its own place, or at the
/// army's where the army's move is animated (Unit::moving), and the army's
/// flag a little aside; the palette's 0x40 on given up to four times the
/// first 16 colours of player 0's scheme (not the owner's: the original
/// reads the first player's), by the army's size; the oval (in no one's
/// colour to another player, for a hidden nationality's army), the marker
/// and the health bar at the defender's place, and none of it where
/// unit_draw draws no unit.
pub fn unit_draw_army(
	cx: &mut UiCx<'_>,
	unit: UnitRef,
	surface: SurfaceAt,
	dx: i32,
	dy: i32,
	palette: Civ3PaletteRef,
	stack: bool,
) {
	let top_id = cx.gs.units[unit].army_top_defender;
	let top = find_unit(cx.gs, top_id).expect("an army's top defender");
	let zoomed = cx.gs.scenario.map_zoomed != 0;
	let moving = cx.gs.units[unit].moving != 0;
	let (tx, ty) = {
		let at = if moving {
			&cx.gs.units[unit].animation
		} else {
			&cx.gs.units[top].animation
		};
		(at.status.current_x, at.status.current_y)
	};
	let animation = &cx.gs.units[unit].animation;
	let (mut tx, mut ty, mut x, mut y) = (
		tx,
		ty,
		animation.status.current_x,
		animation.status.current_y,
	);
	if zoomed {
		tx /= 2;
		ty /= 2;
		x /= 2;
		y /= 2;
	}
	tx -= dx;
	ty -= dy;
	y -= dy;
	x = x - dx + if zoomed { 20 } else { 40 };
	if animation.status.current_animation == 3 && animation.status.current_direction == 2 {
		y += if zoomed { -10 } else { -20 };
	}
	let id = cx.ui.console.id;
	let (screen_player, current) = {
		let console = cx.ui.windows.part::<Console>(id);
		(
			console.screen_player,
			console.current_unit_holder.current_unit,
		)
	};
	let owner = if debug_bits(cx.gs) & REVEAL_ALL != REVEAL_ALL
		&& Unit::has_ability(cx.gs, unit, UnitPrototype::HIDDEN_NATIONALITY as i32)
		&& screen_player != -1
		&& screen_player != 0
		&& screen_player != cx.gs.units[unit].owner
	{
		0
	} else {
		cx.gs.units[unit].owner
	};
	// The defender's palette of the army's own owner either way: the
	// original pushes the owner it compared, not the 0 it keeps for the
	// oval.
	let army_owner = cx.gs.units[unit].owner;
	let top_palette =
		Animation::player_palette(cx.gs, cx.es, &cx.gs.units[top].animation, army_owner);
	let mut colours = scheme_colours(cx.gs, cx.es, 0);
	let size = cx.gs.units[unit].army_size.min(4);
	repeat_colours(&mut colours, size);
	set_army_colours(cx.es, palette, &colours, (size as u32) << 4);
	if !Unit::is_visible_to(cx.gs, unit, screen_player, 1)
		&& debug_bits(cx.gs) & REVEAL_ALL != REVEAL_ALL
	{
		return;
	}
	let kind = cx.gs.units[unit].animation.status.current_animation;
	if cx.gs.game.preferences & Game::SHOW_UNITS_OVER_CITIES == 0
		&& on_city(cx.gs, unit)
		&& current != Some(unit)
		&& !(3..=6).contains(&kind)
	{
		return;
	}
	if cx.gs.game.preferences & Game::SHOW_TEAM_COLOR_DISC != 0 && !on_city(cx.gs, unit) {
		draw_oval(cx, surface, owner, tx, ty);
	}
	if current == Some(unit) {
		ConsoleRender::draw_cursor(cx, tx, ty);
	}
	// The army's frame and then its defender's, each drawn blended onto
	// `surface`, with the screen's under it where that has its key colour.
	draw_frame(cx, unit, surface, x, y, palette);
	draw_frame(cx, top, surface, tx, ty, top_palette);
	let across = tile_width(cx.gs) >> 2;
	let down = tile_height(cx.gs) >> 1;
	unit_draw_health_bar(cx, unit, surface, tx - across, ty - down, stack);
}

/// The unit drawn still in `box` on `surface` (0x005cca00): its idle art
/// attached and decoded facing direction 2 as mirrored (unit_art_mirror's),
/// centred in the box by its trimmed size and its origin, in the screen
/// player's colours as its idle animation has them (its kind made idle for
/// the asking), and an army's with its owner's colours in the palette's
/// 0x40 to 0x7f.
pub fn unit_draw_on_interface(
	cx: &mut UiCx<'_>,
	unit: UnitRef,
	surface: SurfaceAt,
	r#box: &UiRect,
) {
	let art = cx.gs.units[unit]
		.animation
		.info
		.expect("a unit drawn still has its art");
	let idle = cx.es.unit_type_arts[art].flcs.items()[Animation::IDLE as usize];
	let mirrored = cx.es.unit_art_mirror[2];
	{
		let player = &mut cx.gs.units[unit].animation.player;
		player.init(cx.es, idle, 0);
		player.seek_anim(cx.es, mirrored, 1, None);
	}
	let screen_player = cx
		.ui
		.windows
		.part::<Console>(cx.ui.console.id)
		.screen_player;
	let kind = cx.gs.units[unit].animation.status.current_animation;
	cx.gs.units[unit].animation.status.current_animation = 1;
	let palette =
		Animation::player_palette(cx.gs, cx.es, &cx.gs.units[unit].animation, screen_player);
	cx.gs.units[unit].animation.status.current_animation = kind;
	if Unit::has_ability(cx.gs, unit, UnitPrototype::ARMY as i32) {
		let mut colours = scheme_colours(cx.gs, cx.es, cx.gs.units[unit].owner);
		repeat_colours(&mut colours, 4);
		set_army_colours(cx.es, palette, &colours, 0x40);
	}
	let player = &mut cx.gs.units[unit].animation.player;
	let mut sprite = std::mem::take(
		player
			.current_sprite()
			.expect("a unit drawn still has its idle FLC"),
	);
	let y =
		(r#box.bottom - r#box.top) / 2 - sprite.origin_y - sprite.trimmed_height / 2 + r#box.top;
	let x =
		(r#box.right - r#box.left) / 2 - sprite.origin_x - sprite.trimmed_width / 2 + r#box.left;
	with_explosion_palette(cx, |cx, shades| {
		cx.with_surface(surface, |calls, s| {
			let copy = s.clone();
			sprite.draw_civ3_units(
				calls.es(),
				Some(&copy),
				Some(s),
				x as u32,
				y as u32,
				shades,
				Some(palette),
			);
		});
	});
	cx.gs.units[unit].animation.player.sprite = sprite;
}
