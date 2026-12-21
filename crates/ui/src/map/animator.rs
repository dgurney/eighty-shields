//! The animator's frame, its reset at a load, its messages, units and
//! animations; with the map's list to redraw erased and whether a player
//! sees a unit.
//!
//! The animator is the main screen's (`Console::render`, the global
//! animator), and the original has one, so its methods are associated
//! functions of its type that find it there. Its marker, an animation of
//! its own, is lent into the engine's arena of animations while an
//! animation's step reaches it (`with_marker`), as the steps take an
//! animation by its place.

use civ3_engine::animation::Animation;
use civ3_engine::pcx::BufferOwner;
use civ3_engine::regions::UiRect;
use civ3_engine::unit_art::UnitArt;
use civ3_game::biq::unit_type::UnitPrototype;
use civ3_game::engine::graphics::unit_art::AnimationAt;
use civ3_game::map::Tile;
use civ3_game::net::multiplayer::is_multiplayer;
use civ3_game::player::Leader;
use civ3_game::state::{GameState, find_unit};
use civ3_game::tile_effect::TileEffectRef;
use civ3_game::unit::{Unit, UnitRef};

use crate::animator_state::{ConsoleMessageAt, ConsoleRender};
use crate::controls::window::window_redraw;
use crate::engine::form::{GraphicWindow, SurfaceAt, Window};
use crate::engine::graphics::animation::AnimationPalette;
use crate::engine::graphics::animation_step::AnimationStep;
use crate::engine::graphics::unit_art::{UnitArtSteps, animation, animation_mut};
use crate::engine::window::window_helpers::jgl_surface_of;
use crate::main_screen::{Console, ConsoleMessage, GameInterface, MapRedrawList};
use crate::map::map_renderer::{
	draw_fog_of_war, paint_world, update_fog_of_war, with_explosion_palette,
};
use crate::map::map_view::screen_shake;
use crate::map::unit_draw::{unit_dirty_rect, unit_draw};
use crate::state::{InterfaceState, UiCx};

/// The debug bits (Game::debug_bits) that a network game clears, and the
/// one that shows everything (as `civ3_game::unit::unit_move`'s).
const NETWORK_CLEARED: u32 = 0x0c;
const REVEAL_ALL: u32 = 0x08;

/// The animator, the main screen's.
pub(crate) fn animator(ui: &InterfaceState) -> &ConsoleRender {
	&ui.windows.part::<Console>(ui.console.id).render
}

pub(crate) fn animator_mut(ui: &mut InterfaceState) -> &mut ConsoleRender {
	&mut ui.windows.part_mut::<Console>(ui.console.id).render
}

fn screen(ui: &InterfaceState) -> &Console {
	ui.windows.part::<Console>(ui.console.id)
}

fn screen_mut(ui: &mut InterfaceState) -> &mut Console {
	ui.windows.part_mut::<Console>(ui.console.id)
}

/// The map message at its slot among the main screen's.
fn message(ui: &InterfaceState, message: ConsoleMessageAt) -> &ConsoleMessage {
	&screen(ui).console_messages[message.0 as usize]
}

fn message_mut(ui: &mut InterfaceState, message: ConsoleMessageAt) -> &mut ConsoleMessage {
	&mut screen_mut(ui).console_messages[message.0 as usize]
}

/// The rectangle of its left, top, right and bottom, as the animator keeps
/// its dirty one and a message's place.
fn rect([left, top, right, bottom]: [i32; 4]) -> UiRect {
	UiRect {
		left,
		top,
		right,
		bottom,
	}
}

fn corners(rect: UiRect) -> [i32; 4] {
	[rect.left, rect.top, rect.right, rect.bottom]
}

/// `f` of the animator's marker, lent into the engine's arena of
/// animations meanwhile, by its place there.
pub(crate) fn with_marker<T>(
	cx: &mut UiCx<'_>,
	f: impl FnOnce(&mut UiCx<'_>, AnimationAt) -> T,
) -> T {
	let marker = std::mem::take(&mut animator_mut(cx.ui).marker);
	let lent = cx.es.animations.insert(marker);
	let result = f(cx, AnimationAt::Engine(lent));
	animator_mut(cx.ui).marker = cx
		.es
		.animations
		.remove(lent)
		.expect("the animator's marker lent");
	result
}

/// A map message ended (0x004f04f0, which ConsoleRender::remove_all_console_messages inlines):
/// its text cleared, the later messages moved down a slot, keeping their
/// indexes.
fn end_message_in(screen: &mut Console, m: ConsoleMessageAt) {
	let message = &mut screen.console_messages[m.0 as usize];
	let at = message.index;
	message.text.data_mut()[0] = 0;
	let a = &mut screen.render;
	let count = a.message_count;
	if at < count - 1 {
		a.messages
			.copy_within((at + 1) as usize..count as usize, at as usize);
	}
	screen.console_messages[m.0 as usize].shown = 0;
	screen.render.message_count -= 1;
}

impl ConsoleRender {
	/// (0x004eec40) One animation frame, and the dirty rectangle presented:
	/// nothing but while the turn waits, the map is to be drawn anew, units
	/// move or it animates. The map drawn anew where it is to be or the
	/// screen scrolled (its views, the middle tile's origins, made again
	/// where the view wraps), or its tiles seen anew redrawn; the units and
	/// the animations gathered every eighth frame or where the map was
	/// drawn; the turn window cleared (its dirty rectangle, or all of it in
	/// a mode or where the cursor is kept), the messages' log and the
	/// mode's path drawn; the spent units dropped and the rest stepped; the
	/// animations, units, deaths and messages drawn; and the screen or the
	/// turn window presented, shaken where the map shakes.
	pub fn update_frame(cx: &mut UiCx<'_>) {
		let now = civ3_core::timer::counter();
		animator_mut(cx.ui).now = now;
		// The time since the last frame, in seconds, as a float.
		let a = animator(cx.ui);
		let delta = (a.now as u64).wrapping_sub(a.last as u64) as i64;
		let elapsed = (delta as f64 / a.frequency as f64) as f32;
		let screen_data = screen(cx.ui);
		if screen_data.turn_waiting == 0
			&& a.map_redraw == 0
			&& a.moving_count <= 0
			&& a.animating == 0
		{
			return;
		}
		let (drawn, changed_rect) =
			crate::phone::with_map_update(cx, crate::phone::MapUpdate::Deferred, |cx| {
				Self::draw_frame(cx, elapsed)
			});
		let id = cx.ui.console.id;
		let map_form = cx.ui.turn_window();
		let a = animator_mut(cx.ui);
		a.dirty = corners(rect(a.dirty).united(changed_rect));
		let (present_all, shaking) = (a.present_all, a.shaking);
		if drawn || present_all != 0 || shaking != 0 {
			if shaking != 0 {
				screen_shake(cx);
			}
			if drawn {
				crate::phone::map_drawn(cx);
			}
			GraphicWindow::present_window(cx, id);
			animator_mut(cx.ui).present_all = 0;
		} else {
			GraphicWindow::present_window(cx, map_form);
		}
		let frames = &mut cx.ui.animator_frames;
		*frames = if *frames == 7 { 0 } else { *frames + 1 };
		let a = animator_mut(cx.ui);
		a.last = a.now;
		a.dirty = corners(changed_rect);
	}

	fn draw_frame(cx: &mut UiCx<'_>, elapsed: f32) -> (bool, UiRect) {
		let id = cx.ui.console.id;
		let screen_data = screen(cx.ui);
		let (map_form, gui) = (screen_data.turn_window.id, screen_data.game_interface.id);
		let map_canvas = SurfaceAt::Form(map_form);
		let screen_surface = SurfaceAt::Form(id);
		// Whether the middle tile is past the map's end, where it wraps, by
		// the renderer's offsets of its view.
		let (x_wrap, y_wrap) = {
			let gs = &*cx.gs;
			let map = &gs.scenario.map;
			let renderer = &map.renderer;
			let zoomed = map.is_zoomed(gs);
			let x_wrap = map.wrap_flags & civ3_game::map::Civ3World::WRAPS_X != 0 && {
				let half = (if zoomed { 0x40u32 } else { 0x80 }) / 2;
				let limit = (half * map.width as u32 - renderer.area_right as u32
					+ renderer.area_left as u32) as i32;
				screen_data.scroll_x > limit
			};
			let y_wrap = map.wrap_flags & civ3_game::map::Civ3World::WRAPS_Y != 0 && {
				let half = (if zoomed { 0x20u32 } else { 0x40 }) / 2;
				let limit = (half * map.height as u32 - renderer.area_bottom as u32
					+ renderer.area_top as u32) as i32;
				screen_data.scroll_y > limit
			};
			(x_wrap, y_wrap)
		};
		let state = jgl_surface_of(cx, map_canvas)
			.map_or(0xff, |jgl| cx.es.jgl_state.surfaces[jgl].clear_colour());
		let flush = |cx: &mut UiCx<'_>| {
			cx.ui
				.windows
				.part_mut::<GameInterface>(gui)
				.navigator
				.laid_out |= 1;
			window_redraw(cx, gui);
			let list = &mut screen_mut(cx.ui).map_list;
			let last = list.places.len();
			map_list_erase(list, 0, last);
		};
		let player = screen(cx.ui).screen_player;
		let (a, screen_data) = (animator(cx.ui), screen(cx.ui));
		let drawn = if a.map_redraw == 0
			&& a.scroll_x == screen_data.scroll_x
			&& a.scroll_y == screen_data.scroll_y
		{
			let redraw = a.sight_redraw != 0;
			if redraw {
				update_fog_of_war(cx, player, screen_surface);
				flush(cx);
				animator_mut(cx.ui).sight_redraw = 0;
				screen_mut(cx.ui).city_site_drawn = 0;
			}
			redraw
		} else {
			GraphicWindow::fill(cx, map_form, state);
			let (scroll_x, scroll_y) = {
				let screen_data = screen(cx.ui);
				(screen_data.scroll_x, screen_data.scroll_y)
			};
			let a = animator_mut(cx.ui);
			a.scroll_x = scroll_x;
			a.scroll_y = scroll_y;
			// The middle tile's places a map's width or height back, where
			// the view wraps.
			let gs = &*cx.gs;
			let map = &gs.scenario.map;
			let zoomed = map.is_zoomed(gs);
			let back_x = (scroll_x as u32
				- ((if zoomed { 0x40u32 } else { 0x80 }) / 2) * map.width as u32)
				as i32;
			let back_y = (scroll_y as u32
				- ((if zoomed { 0x20u32 } else { 0x40 }) / 2) * map.height as u32)
				as i32;
			let views = &mut animator_mut(cx.ui).views;
			views[0] = scroll_x;
			views[1] = scroll_y;
			if x_wrap {
				if y_wrap {
					views[3] = scroll_y;
					views[4] = scroll_x;
					views[2] = back_x;
					views[5] = back_y;
					views[6] = back_x;
					views[7] = back_y;
				} else {
					views[2] = back_x;
					views[3] = scroll_y;
				}
			} else if y_wrap {
				views[2] = scroll_x;
				views[3] = back_y;
			}
			paint_world(cx, player, screen_surface, None);
			draw_fog_of_war(cx, player, screen_surface, None);
			flush(cx);
			let a = animator_mut(cx.ui);
			a.map_redraw = 0;
			a.sight_redraw = 0;
			screen_mut(cx.ui).city_site_drawn = 0;
			true
		};
		if cx.ui.animator_frames == 0 || drawn {
			ConsoleRender::update_visible_units(cx);
			ConsoleRender::queue_animations(cx);
		}
		// The cursor's state by the mode, kept where the screen asks it to.
		let mode = screen(cx.ui).mode;
		if (mode == 0 || mode == Window::ARROW_CURSOR) && animator(cx.ui).keep_cursor == 0 {
			let mut dirty = rect(animator(cx.ui).dirty);
			GraphicWindow::fill_area(cx, map_form, &mut dirty, state);
		} else {
			GraphicWindow::fill(cx, map_form, state);
			animator_mut(cx.ui).keep_cursor = 0;
		}
		GameInterface::draw_chat(cx, gui);
		let screen_data = screen(cx.ui);
		if screen_data.mode != 0 && screen_data.mode != Window::ARROW_CURSOR {
			if screen_data.dragging != 0 && (screen_data.mode == 1 || screen_data.mode == 0x12) {
				Console::draw_goto(cx, id);
			} else {
				Console::mode_path(cx, id);
			}
		}
		// The spent timers dropped, the rest moved up.
		let mut k = 0;
		while k < animator(cx.ui).timer_count {
			let a = animator(cx.ui);
			let timer = a.timers[k as usize];
			let spent = timer.is_some_and(|u| cx.gs.units[u].id < 0);
			if !spent {
				k += 1;
				continue;
			}
			let a = animator_mut(cx.ui);
			let count = a.timer_count;
			if k < count - 1 {
				a.timers
					.copy_within((k + 1) as usize..count as usize, k as usize);
			}
			a.timer_count -= 1;
		}
		let (timers, count, animations) = {
			let a = animator(cx.ui);
			(a.timers, a.timer_count, a.animations.items.clone())
		};
		UnitArt::step_animations(cx, elapsed.to_bits(), &timers, count, &animations);
		let mut changed_rect = UiRect::default();
		let mut k = 0usize;
		while k < animator(cx.ui).animations.items.len() {
			let at = animator(cx.ui).animations.items[k];
			k += 1;
			let anim = animation(cx, at);
			if anim.info.is_none() || anim.status.current_animation == 6 {
				continue;
			}
			let (tile_x, tile_y) = (anim.status.tile_x, anim.status.tile_y);
			let t = civ3_game::state::map::tile_at(cx.gs, tile_x, tile_y);
			Animation::draw_init(cx, at, 0, -1);
			let (mut at_x, at_y) = ConsoleRender::place(cx, tile_x, tile_y, x_wrap, y_wrap);
			// On a volcano (0x005da570, inlined), moved with its eruption.
			let tile = &cx.gs.tiles[t];
			if tile.terrain_type() as u32 == Tile::VOLCANO as u32 {
				tile.volcano_offset(cx.gs, &mut at_x);
			}
			let drawn = ConsoleRender::draw_animation(cx, at, at_x, at_y);
			let anim = animation(cx, at);
			if anim.status.current_animation != 1 && anim.visible != 0 {
				Animation::draw(cx, at, map_canvas, at_x, at_y, 1);
			}
			changed_rect = changed_rect.united(drawn);
		}
		ConsoleRender::draw_visible_units(cx, &mut changed_rect, x_wrap, y_wrap);
		ConsoleRender::draw_map_animations(cx, &mut changed_rect, x_wrap, y_wrap, true);
		let mut k = 0;
		while k < animator(cx.ui).message_count {
			// The slot read anew at each use, as the original does.
			let m = animator(cx.ui).messages[k as usize].expect("a shown map message");
			let place = ConsoleMessage::calculate_rect(cx, m);
			let m = animator(cx.ui).messages[k as usize].expect("a shown map message");
			if message(cx.ui, m).on_screen != 0 {
				changed_rect = changed_rect.united(rect(place));
				ConsoleMessage::draw(cx, m, map_canvas, screen_surface);
			}
			let m = animator(cx.ui).messages[k as usize].expect("a shown map message");
			let now = civ3_core::timer::milliseconds();
			let shown = message(cx.ui, m);
			if now.wrapping_sub(shown.shown_at) > shown.duration {
				end_message_in(screen_mut(cx.ui), m);
			}
			k += 1;
		}
		(drawn, changed_rect)
	}

	/// (0x004eea00) Its animations, units and messages cleared on a load.
	/// forget_unit takes the unit out of `timers` and moves the ones after
	/// it up, so the loop steps over the next one: every other unit stays in
	/// `timers` (its count is cleared below all the same), as in the
	/// original.
	pub fn reset(&mut self, gs: &mut GameState) {
		let mut i = 0;
		while i < self.timer_count {
			let unit = self.timers[i as usize].expect("an animated unit");
			let unit_data = &mut gs.units[unit];
			unit_data.has_animation_focus = 0;
			unit_data.animation.redraw_underlying_unit = 0;
			self.forget_unit(gs, unit);
			i += 1;
		}
		for &unit in &self.battle_units.items {
			gs.units[unit].in_battle_animation = 0;
		}
		self.battle_units.items.clear();
		self.animations.items.clear();
		self.moving_count = 0;
		self.timer_count = 0;
		self.message_count = 0;
		self.battle_shown = 0;
		self.map_redraw = 0;
		self.sight_redraw = 0;
		self.keep_cursor = 0;
		self.present_all = 0;
		self.suspend_frames = 0;
		self.animating = 0;
		self.shaking = 0;
		self.dirty = [0; 4];
	}

	/// (0x004f04c0) A map message added to those shown, while there is room
	/// for it (0x32): its index its slot.
	pub fn add_console_message(cx: &mut UiCx<'_>, message: ConsoleMessageAt) {
		let count = animator(cx.ui).message_count;
		if count >= 0x32 {
			return;
		}
		message_mut(cx.ui, message).index = count;
		let a = animator_mut(cx.ui);
		a.messages[count as usize] = Some(message);
		a.message_count += 1;
	}

	/// (0x004f04f0)
	pub fn remove_console_message(cx: &mut UiCx<'_>, message: ConsoleMessageAt) {
		end_message_in(screen_mut(cx.ui), message);
	}

	/// (0x004f05d0) The first shown message whose place (worked out again)
	/// meets `rect`, or none.
	pub fn intersect_console_messages(
		cx: &mut UiCx<'_>,
		area: &[i32; 4],
	) -> Option<ConsoleMessageAt> {
		let area = rect(*area);
		let mut k = 0;
		while k < animator(cx.ui).message_count {
			let m = animator(cx.ui).messages[k as usize].expect("a shown map message");
			if message(cx.ui, m).shown != 0
				&& !area
					.intersect(rect(ConsoleMessage::calculate_rect(cx, m)))
					.empty()
			{
				return animator(cx.ui).messages[k as usize];
			}
			k += 1;
		}
		None
	}

	/// Every shown map message ended, from the last.
	pub fn remove_all_console_messages(screen: &mut Console) {
		let count = screen.render.message_count;
		for slot in (0..count).rev() {
			let m = screen.render.messages[slot as usize].expect("a shown map message");
			end_message_in(screen, m);
		}
	}

	/// (0x004f02c0) A finished unit taken out of the moving units, the ones
	/// after it moved down. Its result (the count where it is not there, its
	/// slot, or the address of its slot where others moved), nothing reads.
	pub fn remove_moving_unit(&mut self, unit: UnitRef) {
		let count = self.moving_count;
		let Some(i) = (0..count).find(|&i| self.moving[i as usize] == Some(unit)) else {
			return;
		};
		if i < count - 1 {
			self.moving
				.copy_within((i + 1) as usize..count as usize, i as usize);
		}
		self.moving_count -= 1;
	}

	/// (0x004f0320) The animation's frame's rectangle on the screen at its
	/// place less (x, y), halved toward the screen's middle zoomed out. The
	/// original also returns the frame's trimmed height, which nothing reads.
	pub fn draw_animation(cx: &mut UiCx<'_>, at: AnimationAt, x: i32, y: i32) -> UiRect {
		let (sw, sh, zoomed) = {
			let scenario = &cx.gs.scenario;
			(
				scenario.screen_width,
				scenario.screen_height,
				scenario.map_zoomed != 0,
			)
		};
		let a = animation_mut(cx, at);
		let (mut left, mut top) = (a.status.current_x - x, a.status.current_y - y);
		// The frame's sprite, asked of the animation's FLC player.
		let sprite = a
			.player
			.current_sprite()
			.expect("a drawn animation's player has its FLC");
		let (width, height) = (sprite.width, sprite.height);
		let (trimmed_width, trimmed_height) = (sprite.trimmed_width, sprite.trimmed_height);
		if zoomed {
			let mx = (sw as u32 as i32) >> 1;
			left = ((left - mx) >> 1) + mx;
			let my = (sh as u32 as i32) >> 1;
			top = ((top - my) >> 1) + my;
		}
		let left = sprite.origin_x - (width >> 1) + left;
		let top = sprite.origin_y - (height >> 1) + top;
		UiRect {
			left,
			top,
			right: left + trimmed_width,
			bottom: top + trimmed_height,
		}
	}

	/// (0x004f0b90) The view's origin of the tile (x, y), by the map's
	/// wrap: the views (ConsoleRender::views) are the middle's, then a map's
	/// width back, its height back, and both, as ConsoleRender::update_frame makes
	/// them.
	pub fn place(cx: &UiCx<'_>, x: i32, y: i32, x_wrap: bool, y_wrap: bool) -> (i32, i32) {
		let map = &cx.gs.scenario.map;
		let (half_width, half_height) = (map.width >> 1, map.height >> 1);
		let view = if x_wrap && y_wrap {
			if x >= half_width {
				if y >= half_height { 0 } else { 2 }
			} else if y >= half_height {
				1
			} else {
				3
			}
		} else if x_wrap {
			usize::from(x < half_width)
		} else if y_wrap {
			usize::from(y < half_height)
		} else {
			0
		};
		let views = &animator(cx.ui).views;
		(views[2 * view], views[2 * view + 1])
	}

	/// (0x004f03e0) The marker's animation in the screen player's colours,
	/// stepped, drawn blended onto the turn window's surface, with the
	/// screen's under it where that has its key colour; none while a battle
	/// is shown.
	pub fn draw_cursor(cx: &mut UiCx<'_>, x: i32, y: i32) {
		if animator(cx.ui).battle_shown & 1 != 0 {
			return;
		}
		let player = screen(cx.ui).screen_player;
		let palette = {
			let marker = &animator(cx.ui).marker;
			Animation::player_palette(cx.gs, cx.es, marker, player)
		};
		with_marker(cx, |cx, marker| {
			Animation::draw_init(cx, marker, 5, -1);
		});
		let id = cx.ui.console.id;
		let under = SurfaceAt::Form(id);
		let onto = SurfaceAt::Form(screen(cx.ui).turn_window.id);
		let zoomed = cx.gs.scenario.map_zoomed != 0;
		let mut marker = std::mem::take(&mut animator_mut(cx.ui).marker);
		with_explosion_palette(cx, |cx, shades| {
			let sprite = marker
				.player
				.current_sprite()
				.expect("the marker's player has its FLC");
			let (height, width) = (sprite.height, sprite.width);
			cx.with_surfaces(under, onto, |calls, under, onto| {
				let es = calls.es();
				if !zoomed {
					sprite.draw_civ3_units(
						es,
						Some(under),
						Some(onto),
						(x - (width >> 1)) as u32,
						(y - (height >> 1)) as u32,
						shades,
						Some(palette),
					);
				} else {
					sprite.draw_civ3_units_scaled(
						es,
						Some(under),
						Some(onto),
						(x - (width >> 2)) as u32,
						(y - (height >> 2)) as u32,
						1,
						1,
						2,
						shades,
						Some(palette),
					);
				}
			});
		});
		animator_mut(cx.ui).marker = marker;
	}

	/// (0x004f0780) The deaths' animations (or the others', without
	/// `deaths`) drawn, each at its tile's view, moved with a volcano's
	/// eruption, and their rectangles joined into `changed`.
	pub fn draw_map_animations(
		cx: &mut UiCx<'_>,
		changed: &mut UiRect,
		x_wrap: bool,
		y_wrap: bool,
		deaths: bool,
	) {
		let turn_window = screen(cx.ui).turn_window.id;
		let mut k = 0usize;
		while k < animator(cx.ui).animations.items.len() {
			let at = animator(cx.ui).animations.items[k];
			k += 1;
			let anim = animation(cx, at);
			if anim.info.is_none() || (anim.status.current_animation == Animation::DEATH) != deaths
			{
				continue;
			}
			// Its tile by its x and y's words, as the original indexes it.
			let (tile_x, tile_y) = (anim.status.tile_x, anim.status.tile_y);
			let gs = &*cx.gs;
			let map = &gs.scenario.map;
			let index =
				((map.width >> 1) as u32 * tile_y as u32 + u32::from(tile_x as u16 >> 1)) & 0xffff;
			let tile = map.tile(gs, index as i32);
			Animation::draw_init(cx, at, 0, -1);
			let (mut at_x, at_y) = ConsoleRender::place(cx, tile_x, tile_y, x_wrap, y_wrap);
			let tile_data = &cx.gs.tiles[tile];
			if tile_data.is_volcano() {
				tile_data.volcano_offset(cx.gs, &mut at_x);
			}
			let drawn = ConsoleRender::draw_animation(cx, at, at_x, at_y);
			let anim = animation(cx, at);
			if anim.status.current_animation != Animation::IDLE && anim.visible != 0 {
				Animation::draw(cx, at, SurfaceAt::Form(turn_window), at_x, at_y, 1);
			}
			*changed = changed.united(drawn);
		}
	}

	/// (0x004ef9f0) A tile's effect unlinked and destroyed, its animation
	/// taken out of the animations first with `from_animations`: the next
	/// effect, or none where the effect is not in the list.
	pub fn remove_animation(
		cx: &mut UiCx<'_>,
		effect: TileEffectRef,
		from_animations: bool,
	) -> Option<TileEffectRef> {
		if from_animations {
			let v = &mut animator_mut(cx.ui).animations.items;
			// The later ones moved down, then the vector one fewer (a found
			// animation is in it). The original's resize also writes its
			// value, 0, over the flag's argument for its insert, which a
			// shrink never calls; every caller is hand-written and reads
			// nothing of its frame.
			if let Some(i) = v.iter().position(|&a| a == AnimationAt::TileEffect(effect)) {
				v.remove(i);
			}
		}
		let mut at = cx.gs.tile_effects;
		while let Some(e) = at
			&& e != effect
		{
			at = cx.gs.tile_effect_arena[e].next;
		}
		at?;
		let (next, prev) = {
			let e = &cx.gs.tile_effect_arena[effect];
			(e.next, e.prev)
		};
		if let Some(next) = next {
			cx.gs.tile_effect_arena[next].prev = prev;
		}
		if let Some(prev) = prev {
			cx.gs.tile_effect_arena[prev].next = next;
		}
		if cx.gs.tile_effects == Some(effect) {
			cx.gs.tile_effects = next;
		}
		let mut removed = cx
			.gs
			.tile_effect_arena
			.remove(effect)
			.expect("a listed effect");
		UnitArt::release_animation(cx.es, &mut removed.animation);
		removed.animation.destruct(cx.es);
		next
	}

	/// (0x004ef740) A unit taken out of the animated units (its marks of
	/// them cleared) and out of a battle's units.
	pub fn forget_unit(&mut self, gs: &mut GameState, unit_ref: UnitRef) {
		let count = self.timer_count;
		let Some(i) = (0..count).find(|&i| self.timers[i as usize] == Some(unit_ref)) else {
			return;
		};
		let unit = &mut gs.units[unit_ref];
		unit.has_animation_focus = 0;
		unit.animation.redraw_underlying_unit = 0;
		if i < count - 1 {
			self.timers
				.copy_within((i + 1) as usize..count as usize, i as usize);
		}
		// Out of the battle's units as remove_animation takes an animation
		// out of the animations.
		if let Some(j) = self.battle_units.items.iter().position(|&b| b == unit_ref) {
			self.battle_units.items.remove(j);
		}
		self.timer_count -= 1;
	}

	/// (0x004f08f0) The animated units drawn on the turn window, each at its
	/// tile's view, their rectangles joined into `changed`: in a network
	/// game an attacking army's units (and an attacking unit) queued to
	/// idle first; an army's top defender's frame decoded with its own (its
	/// id dropped where the list has no such unit).
	pub fn draw_visible_units(cx: &mut UiCx<'_>, changed: &mut UiRect, x_wrap: bool, y_wrap: bool) {
		let turn_window = screen(cx.ui).turn_window.id;
		let has = |gs: &GameState, unit_ref: UnitRef, ability: u32| {
			Unit::has_ability(gs, unit_ref, ability as i32)
		};
		// An attack's animation (kinds 3 to 5) of a unit that is
		// network_ready.
		let attacking = |gs: &GameState, unit_ref: UnitRef| {
			let unit = &gs.units[unit_ref];
			(3..=5).contains(&unit.animation.status.current_animation) && unit.network_ready != 0
		};
		// The idle kind queued through a 4-byte setter folded with the tile
		// base's set_resource (which writes `this`+8), called on the
		// animation's summary at 4: its required_animation.
		let queue_idle = |gs: &mut GameState, unit_ref: UnitRef| {
			gs.units[unit_ref]
				.animation
				.status
				.set_required_animation(Animation::IDLE)
		};
		let mut k = 0;
		while k < animator(cx.ui).timer_count {
			let u = animator(cx.ui).timers[k as usize].expect("an animated unit");
			k += 1;
			let gs = &mut *cx.gs;
			let (ux, uy) = (gs.units[u].x, gs.units[u].y);
			let map = &gs.scenario.map;
			if !(0..map.width).contains(&ux) || !(0..map.height).contains(&uy) {
				continue;
			}
			if is_multiplayer(gs) && has(gs, u, UnitPrototype::ARMY) && attacking(gs, u) {
				// The army's units on its tile, by the tile's chain.
				let mut cursor = 0;
				let mut id = if gs.scenario.map.in_bounds(ux, uy) {
					let tile = civ3_game::state::map::tile_at(gs, ux, uy);
					let first = gs.tiles[tile].stack_index();
					gs.tile_units.get(first, &mut cursor)
				} else {
					-1
				};
				let army_id = gs.units[u].id;
				while id != -1 {
					if let Some(member) = find_unit(gs, id)
						&& gs.units[member].container == army_id
					{
						queue_idle(gs, member);
					}
					let at = cursor;
					let chains = &gs.tile_units;
					match &chains.slots {
						Some(slots) if (0..=chains.last).contains(&at) => {
							let slot = slots[at as usize];
							cursor = slot.next;
							id = slot.unit;
						}
						_ => {
							id = chains.no_unit;
							cursor = -1;
						}
					}
				}
			}
			if is_multiplayer(gs) && attacking(gs, u) {
				queue_idle(gs, u);
			}
			Animation::draw_init(cx, AnimationAt::Unit(u), 0, -1);
			if has(cx.gs, u, UnitPrototype::ARMY) {
				let top = cx.gs.units[u].army_top_defender;
				if (0..=cx.gs.unit_list.last).contains(&top) {
					match find_unit(cx.gs, top) {
						Some(defender) => {
							Animation::draw_init(cx, AnimationAt::Unit(defender), 0, -1);
						}
						None => cx.gs.units[u].army_top_defender = -1,
					}
				}
			}
			let (ux, uy) = (cx.gs.units[u].x, cx.gs.units[u].y);
			let (view_x, view_y) = ConsoleRender::place(cx, ux, uy, x_wrap, y_wrap);
			let rect = unit_dirty_rect(cx, u, view_x, view_y);
			if cx.gs.units[u].animation.visible != 0 {
				unit_draw(cx, u, SurfaceAt::Form(turn_window), view_x, view_y, true);
			}
			*changed = changed.united(rect);
		}
	}

	/// (0x004ef410) The visible animated units gathered anew: their marks
	/// cleared; then, of the screen's tiles from the right, the unit the
	/// screen shows (with the one under a moving or fighting one, out of any
	/// container, where the screen player sees it or has its owner's
	/// military map, or everything is shown), and the battle's units.
	pub fn update_visible_units(cx: &mut UiCx<'_>) {
		let count = animator(cx.ui).timer_count;
		for k in 0..count {
			let u = animator(cx.ui).timers[k as usize].expect("an animated unit");
			let unit = &mut cx.gs.units[u];
			unit.has_animation_focus = 0;
			if unit.animation.holds_art != 0 {
				unit.animation.redraw_underlying_unit = 0;
			}
		}
		if is_multiplayer(cx.gs) {
			for id in 0..=cx.gs.unit_list.last {
				if let Some(unit_ref) = find_unit(cx.gs, id) {
					cx.gs.units[unit_ref].has_animation_focus = 0;
				}
			}
		}
		animator_mut(cx.ui).timer_count = 0;
		// A unit added where the array has room: the original writes on
		// past its 0x400.
		let add = |ui: &mut InterfaceState, unit_ref: UnitRef| {
			let a = animator_mut(ui);
			if let Some(slot) = a.timers.get_mut(a.timer_count as usize) {
				*slot = Some(unit_ref);
				a.timer_count += 1;
			}
		};
		let id = cx.ui.console.id;
		// The screen's tiles, which nothing below moves.
		let (left, right, top, bottom) = {
			let screen_data = screen(cx.ui);
			(
				screen_data.screen_tile_left,
				screen_data.screen_tile_right,
				screen_data.screen_tile_top,
				screen_data.screen_tile_bottom,
			)
		};
		for y in top..=bottom {
			for x in (left..right).rev() {
				let map = &cx.gs.scenario.map;
				let (wx, wy) = (map.wrap_x(x), map.wrap_y(y));
				if !(0..map.width).contains(&wx)
					|| !(0..map.height).contains(&wy)
					|| (wx ^ wy) & 1 != 0
				{
					continue;
				}
				let Some(unit_ref) = Console::unit_at(cx, id, wx, wy, None) else {
					continue;
				};
				if cx.gs.units[unit_ref].spent != 0 {
					continue;
				}
				let player = screen(cx.ui).screen_player;
				let unit = &cx.gs.units[unit_ref];
				if unit.entering_sight == 0
					&& unit.in_battle_animation == 0
					&& !unit_seen_by(cx.gs, unit_ref, player, wx, wy)
				{
					continue;
				}
				if animator(cx.ui).timer_count >= 0x3ff {
					continue;
				}
				if is_multiplayer(cx.gs) && cx.gs.units[unit_ref].leaving_sight != 0 {
					continue;
				}
				// The unit shown under a moving or fighting one, out of any
				// container, where the screen's player sees its tile or has
				// its owner's military map, or everything is shown.
				let unit = &cx.gs.units[unit_ref];
				if unit.moving != 0 || unit.in_battle_animation != 0 {
					let under = Console::unit_at(cx, id, wx, wy, Some(unit_ref));
					if let Some(under) = under
						&& cx.gs.units[under].container == -1
					{
						let p = screen(cx.ui).screen_player;
						if is_multiplayer(cx.gs) {
							cx.gs.game.debug_bits &= !NETWORK_CLEARED;
						}
						let shown = cx.gs.game.debug_bits & REVEAL_ALL == REVEAL_ALL || {
							let under_unit = &cx.gs.units[under];
							let ty = if wy == -1 { under_unit.y } else { wy };
							let tx = if wx == -1 { under_unit.x } else { wx };
							let owner = under_unit.owner;
							Leader::sees_tile(cx.gs, p, tx, ty)
								|| civ3_game::state::player(cx.gs, p as u32).contact
									[owner as u32 as usize]
									& Leader::MILITARY_MAP
									!= 0
						};
						if shown {
							add(cx.ui, under);
							cx.gs.units[under].has_animation_focus = 1;
						}
					}
				}
				cx.gs.units[unit_ref].has_animation_focus = 1;
				if cx.gs.units[unit_ref].in_battle_animation == 0 {
					add(cx.ui, unit_ref);
				}
			}
		}
		let battle = animator(cx.ui).battle_units.items.clone();
		for b in battle {
			if cx.gs.units[b].id >= 0 {
				add(cx.ui, b);
			}
		}
	}

	/// (0x004efb70) The animations to step gathered anew: the cities' the
	/// screen player sees on the screen's tiles, from the right; the tiles'
	/// effects on the screen that the player sees (an effect whose time is
	/// up removed, and one complete given half a second more); and the
	/// battle's effects.
	pub fn queue_animations(cx: &mut UiCx<'_>) {
		animator_mut(cx.ui).animations.items.clear();
		let screen_player = screen(cx.ui).screen_player;
		// Whether the screen's player sees the tile now, the original's
		// four reads of it: by index for the first (and the second, for an
		// effect's tile), then by place.
		let seen = |gs: &GameState, x: i32, y: i32, two_by_index: bool| {
			let map = &gs.scenario.map;
			let index = ((map.width >> 1) as u32 * y as u32 + u32::from(x as u16 >> 1)) & 0xffff;
			let bit = 1u32 << (civ3_game::state::player(gs, screen_player as u32).id & 0x1f);
			let by_index = map.tile(gs, index as i32);
			let at = civ3_game::state::map::tile_at(gs, x, y);
			let v0 = gs.tiles[by_index].visible[0];
			let v1 = if two_by_index {
				gs.tiles[by_index].visible[1]
			} else {
				gs.tiles[at].visible[1]
			};
			let v2 = gs.tiles[at].visible[2];
			let recon = gs.tiles[at].visible_by_recon;
			(recon | v2 | v1 | v0) & bit != 0
		};
		// The screen's columns from the right, a map's width on where they
		// wrap past its edge, and its rows down to the bottom, a map's
		// height on.
		let (left, top, mut right, mut bottom) = {
			let screen_data = screen(cx.ui);
			(
				screen_data.screen_tile_left,
				screen_data.screen_tile_top,
				screen_data.screen_tile_right,
				screen_data.screen_tile_bottom,
			)
		};
		let (width, height) = (cx.gs.scenario.map.width, cx.gs.scenario.map.height);
		if right < left {
			right += width;
		}
		if bottom < top {
			bottom += height;
		}
		for y in top..=bottom {
			for x in (left..right).rev() {
				let map = &cx.gs.scenario.map;
				let (wx, wy) = (map.wrap_x(x), map.wrap_y(y));
				if !(0..map.width).contains(&wx)
					|| !(0..map.height).contains(&wy)
					|| (wx ^ wy) & 1 != 0
				{
					continue;
				}
				let Some(city) = civ3_game::map::map::city_at(cx.gs, wx, wy) else {
					continue;
				};
				if !seen(cx.gs, wx, wy, false) || cx.gs.cities[city].animation_id <= 0 {
					continue;
				}
				animator_mut(cx.ui)
					.animations
					.append(AnimationAt::City(city));
			}
		}
		// The screen's corners wrapped onto the map, as the effects' places
		// are.
		let wrapped = |v: i32, size: i32, wraps: bool| {
			if !wraps {
				v
			} else if v < 0 {
				v + size
			} else if v >= size {
				v - size
			} else {
				v
			}
		};
		let flags = cx.gs.scenario.map.wrap_flags;
		let (wx, wy) = (
			flags & civ3_game::map::Civ3World::WRAPS_X != 0,
			flags & civ3_game::map::Civ3World::WRAPS_Y != 0,
		);
		let (l, t, r, b) = {
			let screen_data = screen(cx.ui);
			(
				screen_data.screen_tile_left,
				screen_data.screen_tile_top,
				screen_data.screen_tile_right,
				screen_data.screen_tile_bottom,
			)
		};
		let (left_at, right_at) = (wrapped(l, width, wx), wrapped(r, width, wx));
		let (top_at, bottom_at) = (wrapped(t, height, wy), wrapped(b, height, wy));
		// Within [from, to], or outside (to, from) where the view wraps.
		let within = |v: i32, from: i32, to: i32| {
			if from < to {
				(from..=to).contains(&v)
			} else {
				v >= from || v <= to
			}
		};
		let mut at = cx.gs.tile_effects;
		while let Some(e) = at {
			let effect = &cx.gs.tile_effect_arena[e];
			if effect.expires_at_ms != 0
				&& (effect.expires_at_ms as u32) < civ3_core::timer::milliseconds()
			{
				at = ConsoleRender::remove_animation(cx, e, false);
				continue;
			}
			let effect = &mut cx.gs.tile_effect_arena[e];
			if effect.animation.status.is_done()
				&& effect.expires_at_ms == 0
				&& effect.random_start == 0
			{
				effect.expires_at_ms = civ3_core::timer::milliseconds().wrapping_add(500) as i32;
			}
			let (x, y) = (effect.x, effect.y);
			let map = &cx.gs.scenario.map;
			if (0..map.width).contains(&x)
				&& (0..map.height).contains(&y)
				&& seen(cx.gs, x, y, true)
				&& within(x, left_at, right_at)
				&& within(y, top_at, bottom_at)
			{
				animator_mut(cx.ui)
					.animations
					.append(AnimationAt::TileEffect(e));
			}
			at = cx.gs.tile_effect_arena[e].next;
		}
		let effects = animator(cx.ui).battle_effects.items.clone();
		for effect in effects {
			animator_mut(cx.ui)
				.animations
				.append(AnimationAt::Engine(effect));
		}
	}

	/// ConsoleRender::add_moving_unit(unit): the unit added to the units whose moves
	/// it animates, while it has room for them (0x200): their count.
	pub fn add_moving_unit(&mut self, unit: UnitRef) -> i32 {
		let n = self.moving_count;
		if n >= 0x200 {
			return n;
		}
		self.moving[n as usize] = Some(unit);
		self.moving_count += 1;
		self.moving_count
	}
}

/// (0x004f0cd0) [first, last) of the map's list to redraw erased, each
/// place after them moved down, as the dword the original copies, its x
/// and y words together. The room past the list's new last, which the
/// original fills with 0xff bytes, is not kept.
pub fn map_list_erase(list: &mut MapRedrawList, first: usize, last: usize) {
	list.places.drain(first..last);
}

/// (0x004f0d20) Whether `player` sees the unit at (x, y), its own place for
/// -1: where the game shows everything (debug_bits' 8, which a network
/// game first clears with 4), else where the tile is seen by the player
/// (any of its visible masks or its reconnaissance), else where the player
/// has the owner's military map. The tile is the map's of the diagonal
/// index, asked anew for each mask, as the original's.
pub fn unit_seen_by(gs: &mut GameState, unit_ref: UnitRef, player: i32, x: i32, y: i32) -> bool {
	if is_multiplayer(gs) {
		gs.game.debug_bits &= !0xc;
	}
	if gs.game.debug_bits & 8 == 8 {
		return true;
	}
	let unit = &gs.units[unit_ref];
	let y = if y == -1 { unit.y } else { y };
	let x = if x == -1 { unit.x } else { x };
	let map = &gs.scenario.map;
	let index = ((map.width >> 1) as u32 * y as u32 + ((x as u32 & 0xffff) >> 1)) & 0xffff;
	let tile = &gs.tiles[map.tile(gs, index as i32)];
	let seen = tile.visible[0] | tile.visible[1] | tile.visible[2] | tile.visible_by_recon;
	let viewer = civ3_game::state::player(gs, player as u32);
	let id = viewer.id as u32;
	seen & (1u32 << (id & 31)) != 0
		|| viewer.contact[unit.owner as u32 as usize] & Leader::MILITARY_MAP != 0
}
