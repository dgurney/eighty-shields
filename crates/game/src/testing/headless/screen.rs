//! The main screen's view of the map and its animator's lists of units, as
//! far as the rules read them or they write the game's units: the interface's
//! Console view (`civ3_ui::main::main_screen_view`), its unit_at
//! (`civ3_ui::map::map_view`) and watches_unit_at, and the ConsoleRender's moving
//! units, collected units, battle units and frame
//! (`civ3_ui::map::{animator, animator_play}`), without their drawing.
//!
//! The view's scroll and the tiles it shows are the CNSL record's fields
//! (the save keeps them); the map's place on the screen is the renderer's
//! area, which the screens' start-up sets. A move it animates arrives at
//! the first end of the moves that looks at it. A frame steps the
//! animations of the units it draws (the engine's steps, `animation`) and
//! presents the window, which the presenter charges to the virtual clock:
//! so the animator's plays and waits take the clock's time as the
//! interface's do.

use civ3_base::F32;
use civ3_base::x86::alldiv;
use civ3_engine::animation::{Animation, AnimationRef};
use civ3_engine::state::EngineState;

use crate::battle_manager::BattleManager;
use crate::biq::unit_type::UnitPrototype;
use crate::city::CityRef;
use crate::map::wrap_coord;
use crate::net::multiplayer::is_multiplayer;
use crate::player::Leader;
use crate::state::units::Stack;
use crate::state::{Cx, GameState, find_unit, player, scenario};
use crate::testing::headless::animation::Step;
use crate::testing::headless::{Headless, console};
use crate::unit::unit_life::unit_set_moving;
use crate::unit::{Unit, UnitRef};

/// The animator's state that the rules see through the units: the units
/// whose moves it animates (`moving`, at most 0x200), the units it draws
/// (`timers`, collected from the tiles shown), the battle's units and
/// effects, and its flags.
#[derive(Default)]
pub struct ConsoleRender {
	pub moving: Vec<UnitRef>,
	pub timers: Vec<UnitRef>,
	pub battle_units: Vec<UnitRef>,
	pub battle_effects: Vec<AnimationRef>,
	pub animating: bool,
	pub battle_shown: u32,
	pub map_redraw: bool,
	pub sight_redraw: bool,
	pub keep_cursor: bool,
	pub shaking: bool,
	/// Where the view was at its last drawing of the whole map.
	pub scroll_x: i32,
	pub scroll_y: i32,
	/// The frames' count of eight (animator_frames), at whose 0 a frame
	/// collects the units anew.
	pub frames: u32,
	/// The counter's reading at the last frame (ConsoleRender::last).
	pub last: i64,
	/// The presenter's deadline of the window's blits, on the virtual
	/// clock.
	pub blit_deadline: u64,
}

/// Room for the units it animates or draws.
const MOST_MOVING: usize = 0x200;
const MOST_TIMERS: usize = 0x3ff;

/// The debug bits: everything shown (8), which a network game clears with 4.
const NETWORK_CLEARED: u32 = 0x0c;
const REVEAL_ALL: u32 = 0x08;

/// The zoom's tile, in pixels: 0x80 wide and 0x40 high, half as much zoomed
/// out.
fn tile_width(gs: &GameState) -> i32 {
	if gs.scenario.map.is_zoomed(gs) {
		0x40
	} else {
		0x80
	}
}
fn tile_height(gs: &GameState) -> i32 {
	if gs.scenario.map.is_zoomed(gs) {
		0x20
	} else {
		0x40
	}
}

impl Headless {
	fn view(&self, at: usize) -> i32 {
		self.console.dword(at)
	}

	/// Console::tile_on_screen: whether (x, y) is within the tiles shown,
	/// `margin` tiles in from their edges.
	pub fn view_tile_on_screen(
		&self,
		gs: &GameState,
		x: i32,
		y: i32,
		margin_x: i32,
		margin_y: i32,
	) -> bool {
		// Only tiles of the map's diagonal grid, whose x and y are both even
		// or both odd, are shown.
		if (x ^ y) & 1 != 0 {
			return false;
		}
		let map = &gs.scenario.map;
		let mut left = map.wrap_x(self.view(console::SCREEN_TILE_LEFT) + margin_x);
		let right = map.wrap_x(self.view(console::SCREEN_TILE_RIGHT) - margin_x);
		let mut top = map.wrap_y(self.view(console::SCREEN_TILE_TOP) + margin_y);
		let bottom = map.wrap_y(self.view(console::SCREEN_TILE_BOTTOM) - margin_y);
		let wraps = map.wrap_flags;
		let (width, height) = (map.width, map.height);
		// Where the shown tiles run across the map's edge, a tile past it is
		// counted from the edge, as the left or top one is.
		let across = |wrap: bool, first: &mut i32, last: i32, mut v: i32, size: i32| {
			let start = wrap_coord(*first, size, wrap);
			if start <= last {
				return v;
			}
			if v > start && v < size {
				v -= size;
			}
			if *first > 0 {
				*first -= size;
			}
			v
		};
		let tx = across(
			wraps & crate::map::Civ3World::WRAPS_X != 0,
			&mut left,
			right,
			x,
			width,
		);
		let ty = across(
			wraps & crate::map::Civ3World::WRAPS_Y != 0,
			&mut top,
			bottom,
			y,
			height,
		);
		tx > left && tx < right && ty > top && ty < bottom
	}

	/// Console::center_on: the view scrolled to put (x, y) in the middle
	/// of the map's area; the city screen, which would keep it in a network
	/// game, is never shown here.
	pub fn view_center_on(&mut self, gs: &GameState, mut x: i32, y: i32, force: bool) {
		// A tile off the diagonal grid is taken for the one beside it.
		if (x & 1) != (y & 1) {
			if x & 1 != 0 {
				x -= 1;
			}
			if y & 1 != 0 {
				x += 1;
			}
		}
		let px = (x + 1) * (tile_width(gs) / 2);
		let py = (y + 1) * (tile_height(gs) / 2);
		let renderer = &gs.scenario.map.renderer;
		let (w, h) = (
			renderer.area_right - renderer.area_left,
			renderer.area_bottom - renderer.area_top,
		);
		self.view_scroll_to(gs, px - w / 2, py - h / 2, force);
	}

	/// Console::set_scroll_position: the view's scroll, kept on the map (rounded
	/// where it wraps, else within half a tile of its edges, or with the
	/// flag 4 from 0 to its edge); where it moved, or forced, the tiles
	/// shown anew, one more around, and the map to be drawn anew.
	pub fn view_scroll_to(&mut self, gs: &GameState, px: i32, py: i32, force: bool) {
		let old = (self.view(console::SCROLL_X), self.view(console::SCROLL_Y));
		let (mut sx, mut sy) = (px, py);
		let map = &gs.scenario.map;
		let renderer = &map.renderer;
		let (left, top, right, bottom) = (
			renderer.area_left,
			renderer.area_top,
			renderer.area_right,
			renderer.area_bottom,
		);
		let map_width = (tile_width(gs) / 2) * map.width;
		let map_height = (tile_height(gs) / 2) * map.height;
		let view_height = bottom - top;
		let wraps = map.wrap_flags;
		if wraps & crate::map::Civ3World::WRAPS_X == 0 {
			let last = left - right + map_width;
			let edge = tile_width(gs) / 2;
			sx = if last < edge || sx < edge {
				edge
			} else if sx > last {
				last
			} else {
				sx
			};
		} else if sx < 0 {
			sx += map_width;
		} else if sx > map_width {
			sx -= map_width;
		}
		if wraps & crate::map::Civ3World::WRAPS_Y != 0 {
			if sy < 0 {
				sy += map_height;
			} else if sy > map_height {
				sy -= map_height;
			}
		} else if wraps & 4 != 0 {
			let last = tile_height(gs) / 2 - view_height + map_height;
			sy = if last < 0 || sy < 0 {
				0
			} else if sy > last {
				last
			} else {
				sy
			};
		} else {
			let last = map_height - view_height;
			let edge = tile_height(gs) / 2;
			sy = if last < edge || sy < edge {
				edge
			} else if sy > last {
				last
			} else {
				sy
			};
		}
		self.console.set_dword(console::SCROLL_X, sx);
		self.console.set_dword(console::SCROLL_Y, sy);
		if !force && old == (sx, sy) {
			return;
		}
		let (tw, th) = (tile_width(gs) / 2, tile_height(gs) / 2);
		self.console
			.set_dword(console::SCREEN_TILE_LEFT, (left + sx) / tw - 1);
		self.console
			.set_dword(console::SCREEN_TILE_RIGHT, (right + sx) / tw + 1);
		self.animator.map_redraw = true;
		self.console
			.set_dword(console::SCREEN_TILE_TOP, (top + sy) / th - 1);
		self.console
			.set_dword(console::SCREEN_TILE_BOTTOM, (bottom + sy) / th + 1);
	}

	/// Console::extend_dirty: each bound of the dirty area becomes x or
	/// y where it is -1 (none yet), else the lesser or the greater.
	pub fn view_extend_dirty(&mut self, x: i32, y: i32) {
		let mut extend = |k: usize, v: i32, least: bool| {
			let at = console::DIRTY_AREA + 4 * k;
			let now = self.console.dword(at);
			let v = if now == -1 {
				v
			} else if least {
				v.min(now)
			} else {
				v.max(now)
			};
			self.console.set_dword(at, v);
		};
		extend(0, x, true);
		extend(1, x, false);
		extend(2, y, true);
		extend(3, y, false);
	}

	/// Console::watches_unit_at: whether the screen's player sees the
	/// tile (by any of its visible masks or its reconnaissance) or owns the
	/// unit.
	pub fn view_watches(&self, gs: &GameState, x: i32, y: i32, unit: UnitRef) -> bool {
		let tile = &gs.tiles[crate::state::map::tile_at(gs, x, y)];
		let seen = tile.visible[0] | tile.visible[1] | tile.visible[2] | tile.visible_by_recon;
		let screen = self.screen_player_of();
		let id = player(gs, screen as u32).id as u32;
		seen & 1u32.wrapping_shl(id & 31) != 0 || gs.units[unit].owner == screen
	}

	fn screen_player_of(&self) -> i32 {
		self.console.dword(console::SCREEN_PLAYER)
	}

	/// Console::unit_at: the unit the screen shows on (x, y) but
	/// `except`: one that moves or fights, else one whose animation shows
	/// an action, else the selected one of the screen's player's, else the
	/// best defender of the tile's kind (sea on water), by its defence with
	/// its fortification, by its hit points.
	pub fn unit_at(
		&self,
		gs: &mut GameState,
		x: i32,
		y: i32,
		except: Option<UnitRef>,
	) -> Option<UnitRef> {
		if !gs.scenario.map.in_bounds(x, y) {
			return None;
		}
		// The best defender of each class: land, sea and air.
		let mut best: [Option<UnitRef>; 3] = [None; 3];
		let mut strength_of = [0i32; 3];
		let mut selected = None;
		let screen = self.screen_player_of();
		let in_battle = self.animator.battle_shown & 1 != 0;
		let tile = gs.scenario.map.tile_at(gs, x, y);
		let mut next = 0;
		let mut stack = Stack { next: &mut next };
		let mut id = stack.first(gs, tile);
		while id != -1 {
			'unit: {
				let Some(unit_ref) = find_unit(gs, id).filter(|&u| Some(u) != except) else {
					break 'unit;
				};
				if Unit::containing_army(gs, unit_ref).is_some() {
					break 'unit;
				}
				let unit = &gs.units[unit_ref];
				let active =
					unit.in_battle_animation != 0 || unit.animating_action != 0 || unit.moving != 0;
				// While a battle is shown, a moving or fighting unit takes
				// precedence over group-move hiding and over an idle selected
				// unit earlier in the tile's stack.
				if in_battle && active {
					return Some(unit_ref);
				}
				if unit.stack_move != 0 && unit.has_protectors() {
					break 'unit;
				}
				if active {
					return Some(unit_ref);
				}
				let kind = unit.animation.status.current_animation;
				if !Unit::is_visible_to(gs, unit_ref, screen, 1) {
					if is_multiplayer(gs) {
						gs.game.debug_bits &= !NETWORK_CLEARED;
					}
					if gs.game.debug_bits & REVEAL_ALL != REVEAL_ALL && !matches!(kind, 3 | 4 | 6) {
						break 'unit;
					}
				}
				let unit = &gs.units[unit_ref];
				if (3..=6).contains(&kind) || kind == Animation::VICTORY {
					return Some(unit_ref);
				}
				if Some(unit_ref) == self.current_unit
					&& unit.owner == screen
					&& unit.automated == 0
				{
					if !in_battle {
						return Some(unit_ref);
					}
					selected = Some(unit_ref);
					break 'unit;
				}
				if unit.container != -1 {
					break 'unit;
				}
				let hp =
					(Unit::max_hit_points(gs, unit_ref) - gs.units[unit_ref].damage).clamp(0, 9999);
				// Its defence with its fortification's bonus, by its hit points.
				let class = scenario::unit_type(gs, gs.units[unit_ref].r#type).unit_class;
				let bonus = if let Some(army) = Unit::containing_army(gs, unit_ref) {
					Unit::fortification_bonus(gs, army)
				} else if class == UnitPrototype::LAND {
					let unit = &gs.units[unit_ref];
					let t = gs.scenario.map.tile_at(gs, unit.x, unit.y);
					let fortified = !gs.tiles[t].is_water() && unit.orders == Unit::FORTIFIED;
					if fortified
						&& (Unit::max_move_points(gs, unit_ref) - gs.units[unit_ref].moves_used)
							.clamp(0, 9999)
							> 0
					{
						gs.scenario.rules.fortification_defence_bonus
					} else {
						0
					}
				} else {
					0
				};
				let strength = ((Unit::defence_strength(gs, unit_ref) as u32)
					.wrapping_mul((bonus + 100) as u32)
					.wrapping_mul(hp as u32) as i32)
					/ 100;
				if (0..=2).contains(&class) {
					let c = class as usize;
					if BattleManager::is_best_defensive_unit(
						gs,
						unit_ref,
						strength,
						best[c],
						strength_of[c],
						false,
					) {
						strength_of[c] = strength;
						best[c] = Some(unit_ref);
					}
				}
			}
			id = stack.after(gs);
		}
		if selected.is_some() {
			return selected;
		}
		let [land, sea, air] = best;
		let tile = gs.scenario.map.tile_at(gs, x, y);
		if gs.tiles[tile].is_water() {
			return sea.or(air).or(land);
		}
		land.or(sea).or(air)
	}

	/// The animator's unit_seen_by: whether `player` sees the unit at (x, y):
	/// where the game shows everything, else where the tile is seen by the
	/// player, else where it has the owner's military map.
	fn unit_seen_by(gs: &mut GameState, unit: UnitRef, player_id: i32, x: i32, y: i32) -> bool {
		if is_multiplayer(gs) {
			gs.game.debug_bits &= !NETWORK_CLEARED;
		}
		if gs.game.debug_bits & REVEAL_ALL == REVEAL_ALL {
			return true;
		}
		let (x, y) = (
			if x == -1 { gs.units[unit].x } else { x },
			if y == -1 { gs.units[unit].y } else { y },
		);
		let tile = &gs.tiles[gs.scenario.map.tile_at(gs, x, y)];
		let seen = tile.visible[0] | tile.visible[1] | tile.visible[2] | tile.visible_by_recon;
		let viewer = player(gs, player_id as u32);
		if seen & 1u32.wrapping_shl(viewer.id as u32 & 31) != 0 {
			return true;
		}
		viewer.contact[gs.units[unit].owner as usize] & Leader::MILITARY_MAP != 0
	}

	/// ConsoleRender::update_visible_units: the units it drew last let go, then each
	/// unit the screen shows on the tiles shown that the screen's player
	/// sees (with the one under a moving or fighting one, where seen), then
	/// the battle's living units.
	pub fn collect_units_now(&mut self, gs: &mut GameState) {
		for &u in &self.animator.timers {
			if let Some(unit) = gs.units.get_mut(u) {
				unit.has_animation_focus = 0;
				if unit.animation.holds_art != 0 {
					unit.animation.redraw_underlying_unit = 0;
				}
			}
		}
		if is_multiplayer(gs) {
			for id in 0..=gs.unit_list.last {
				if let Some(unit_ref) = find_unit(gs, id) {
					gs.units[unit_ref].has_animation_focus = 0;
				}
			}
		}
		self.animator.timers.clear();
		let screen = self.screen_player_of();
		let (top, bottom) = (
			self.view(console::SCREEN_TILE_TOP),
			self.view(console::SCREEN_TILE_BOTTOM),
		);
		let (left, right) = (
			self.view(console::SCREEN_TILE_LEFT),
			self.view(console::SCREEN_TILE_RIGHT),
		);
		for y in top..=bottom {
			for x in (left..right).rev() {
				let map = &gs.scenario.map;
				let (wx, wy) = (map.wrap_x(x), map.wrap_y(y));
				if !map.in_bounds(wx, wy) || (wx ^ wy) & 1 != 0 {
					continue;
				}
				let Some(unit_ref) = self.unit_at(gs, wx, wy, None) else {
					continue;
				};
				if gs.units[unit_ref].spent != 0 {
					continue;
				}
				if gs.units[unit_ref].entering_sight == 0
					&& gs.units[unit_ref].in_battle_animation == 0
					&& !Self::unit_seen_by(gs, unit_ref, screen, wx, wy)
				{
					continue;
				}
				if self.animator.timers.len() >= MOST_TIMERS {
					continue;
				}
				if is_multiplayer(gs) && gs.units[unit_ref].leaving_sight != 0 {
					continue;
				}
				// The unit shown under a moving or fighting one, out of any
				// container, where the screen's player sees its tile or has
				// its owner's military map, or everything is shown.
				if gs.units[unit_ref].moving != 0 || gs.units[unit_ref].in_battle_animation != 0 {
					let under = self.unit_at(gs, wx, wy, Some(unit_ref));
					if let Some(under) = under
						&& gs.units[under].container == -1
					{
						if is_multiplayer(gs) {
							gs.game.debug_bits &= !NETWORK_CLEARED;
						}
						let owner = gs.units[under].owner;
						let shown = gs.game.debug_bits & REVEAL_ALL == REVEAL_ALL
							|| Leader::sees_tile(gs, screen, wx, wy)
							|| player(gs, screen as u32).contact[owner as usize]
								& Leader::MILITARY_MAP
								!= 0;
						if shown {
							self.animator.timers.push(under);
							gs.units[under].has_animation_focus = 1;
						}
					}
				}
				gs.units[unit_ref].has_animation_focus = 1;
				if gs.units[unit_ref].in_battle_animation == 0 {
					self.animator.timers.push(unit_ref);
				}
			}
		}
		let animator = &mut self.animator;
		for &b in &animator.battle_units {
			if gs.units.get(b).is_some_and(|b| b.id >= 0) {
				animator.timers.push(b);
			}
		}
	}

	/// ConsoleRender::update_moving_units: of the units whose moves it animates, one whose
	/// animation is complete stops moving and has the unit shown on its tile
	/// drawn again; the others are put at their targets but a unit it draws,
	/// one fighting where the game is no network game, and one in an army it
	/// draws. The list is walked by its places as it shrinks, as the
	/// original walks it.
	pub fn end_moves_now(&mut self, gs: &mut GameState, es: &mut EngineState) {
		let mut i = 0;
		while i < self.animator.moving.len() {
			let u = self.animator.moving[i];
			i += 1;
			if gs.units[u].animation.status.is_done() {
				unit_set_moving(&mut Cx { gs, es, ui: self }, u, 0);
				let (x, y) = (gs.units[u].x, gs.units[u].y);
				if let Some(shown) = self.unit_at(gs, x, y, None) {
					gs.units[shown].animation.redraw_underlying_unit |= 1;
				}
			} else if gs.units[u].has_animation_focus == 0
				&& (gs.units[u].in_battle_animation == 0 || is_multiplayer(gs))
			{
				let army = Unit::containing_army(gs, u);
				if army.is_none_or(|army| gs.units[army].has_animation_focus == 0) {
					// Its arrival, and the debugger's "DRAW ERROR: Focus not
					// on moving unit!".
					gs.units[u].animation.status.set_done();
				}
			}
		}
	}

	/// ConsoleRender::update_frame, without its drawing: nothing where the screen
	/// waits for no turn, nothing is to be drawn and no unit moves or is
	/// animated; else the whole map drawn anew where asked or the view
	/// moved, the units collected anew at every eighth frame or after such
	/// a drawing, the units it drew that have died let go, the animations
	/// of those it draws stepped by the seconds since the last frame, and
	/// the window presented.
	pub fn update_now(&mut self, gs: &mut GameState, es: &mut EngineState) {
		let now = civ3_core::timer::counter();
		let delta = (now as u64).wrapping_sub(self.animator.last as u64) as i64;
		let elapsed = (delta as f64 / civ3_core::timer::frequency() as f64) as f32;
		let animator = &mut self.animator;
		if !self.turn_waiting
			&& !animator.map_redraw
			&& animator.moving.is_empty()
			&& !animator.animating
		{
			return;
		}
		let (sx, sy) = (self.view(console::SCROLL_X), self.view(console::SCROLL_Y));
		let animator = &mut self.animator;
		let drawn = if !animator.map_redraw && animator.scroll_x == sx && animator.scroll_y == sy {
			std::mem::take(&mut animator.sight_redraw)
		} else {
			animator.scroll_x = sx;
			animator.scroll_y = sy;
			animator.map_redraw = false;
			animator.sight_redraw = false;
			true
		};
		if animator.frames == 0 || drawn {
			self.collect_units_now(gs);
		}
		self.animator
			.timers
			.retain(|&t| gs.units.get(t).is_some_and(|u| u.id >= 0));
		self.step_animations(gs, es, elapsed);
		self.present();
		let animator = &mut self.animator;
		animator.frames = if animator.frames == 7 {
			0
		} else {
			animator.frames + 1
		};
		animator.last = now;
	}

	/// UnitArt::step_animations: the step's seconds (the default step's
	/// for more than half a second), then each unit it draws whose art is
	/// held, and the best defender of each living army among them (or the
	/// army's defender forgotten where the list has none holding its art).
	fn step_animations(&self, gs: &mut GameState, es: &mut EngineState, seconds: f32) {
		let half = civ3_base::literals::source::FLOAT_HALF;
		let step = if !(f64::from(seconds) > f64::from(half)) {
			F32::new(seconds)
		} else {
			es.unit_art.default_step
		};
		let current_unit = self.current_unit;
		let update = |gs: &mut GameState, es: &mut EngineState, unit: UnitRef| {
			Step {
				gs,
				es,
				u: unit,
				current_unit,
			}
			.advance_time(step);
		};
		for &u in &self.animator.timers {
			if gs.units[u].id < 0 {
				continue;
			}
			if gs.units[u].animation.holds_art != 0 {
				update(gs, es, u);
			}
			if !Unit::has_ability(gs, u, UnitPrototype::ARMY as i32) {
				continue;
			}
			if Unit::max_hit_points(gs, u) - gs.units[u].damage <= 0 {
				continue;
			}
			let top = gs.units[u].army_top_defender;
			if !(0..=gs.unit_list.last).contains(&top) {
				continue;
			}
			match find_unit(gs, top) {
				Some(d) if gs.units[d].animation.holds_art != 0 => update(gs, es, d),
				_ => gs.units[u].army_top_defender = -1,
			}
		}
	}

	/// The window presented: the presenter charges a whole window's blit
	/// (1/60 s) to the virtual clock, the work since the last blit paying
	/// down its deadline.
	fn present(&mut self) {
		const COST: u64 = 1_000_000 / civ3_core::clock::WINDOW_BLIT_HZ;
		let now = civ3_core::clock::now_us();
		let deadline = &mut self.animator.blit_deadline;
		*deadline = (*deadline + COST).max(now);
		civ3_core::clock::advance_us(*deadline - now);
	}

	/// A frame where the animator runs (ConsoleRender::update_states): the moves' ends
	/// first where any unit moves, then its update. It never runs while a
	/// play-by-email game loads.
	pub fn run_frame(&mut self, gs: &mut GameState, es: &mut EngineState) {
		if self.loading && gs.game.is_pbem != 0 {
			return;
		}
		if !self.animator.moving.is_empty() {
			self.end_moves_now(gs, es);
		}
		self.update_now(gs, es);
	}

	/// ConsoleRender::wait_draw: frames for `ms` milliseconds of the counter, at
	/// least one (the person's input, which `pump` takes, is the
	/// interface's).
	pub fn wait_now(&mut self, gs: &mut GameState, es: &mut EngineState, ms: i32) {
		let start = civ3_core::timer::counter();
		loop {
			self.run_frame(gs, es);
			let now = civ3_core::timer::counter();
			let ticks = (now as u64).wrapping_sub(start as u64);
			let elapsed = alldiv(
				ticks.wrapping_mul(1000) as i64,
				civ3_core::timer::frequency(),
			);
			if elapsed >= i64::from(ms) {
				return;
			}
		}
	}

	/// ConsoleRender::forget_unit: a unit it draws let go (its animation's
	/// fields cleared), out of the units it draws and the battle's.
	pub fn forget_unit_now(&mut self, gs: &mut GameState, unit_ref: UnitRef) {
		let Some(i) = self.animator.timers.iter().position(|&t| t == unit_ref) else {
			return;
		};
		if let Some(unit) = gs.units.get_mut(unit_ref) {
			unit.has_animation_focus = 0;
			unit.animation.redraw_underlying_unit = 0;
		}
		self.animator.timers.remove(i);
		if let Some(j) = self
			.animator
			.battle_units
			.iter()
			.position(|&b| b == unit_ref)
		{
			self.animator.battle_units.remove(j);
		}
	}

	/// ConsoleRender::reset, as a game's units end: its lists of units and
	/// animations emptied and its flags cleared (the fields it clears are
	/// the ending units'); its view, frames' count and clock stay.
	pub fn reset_animator(&mut self) {
		let animator = &mut self.animator;
		animator.moving.clear();
		animator.timers.clear();
		animator.battle_units.clear();
		animator.battle_effects.clear();
		animator.animating = false;
		animator.battle_shown = 0;
		animator.map_redraw = false;
		animator.sight_redraw = false;
		animator.keep_cursor = false;
		animator.shaking = false;
	}

	/// ConsoleRender::wait_draw_unit: the kind queued and a frame; where the
	/// animation does not play it yet, up to five frames more until it
	/// does. Then its start mark cleared and frames until the animation
	/// ends: until the unit has no art, the animation is on its kind's last
	/// frame (a fortification's one before it) or started again, 400
	/// frames have played, or the unit is off the map. The person's input,
	/// which `pump` takes, is the interface's.
	pub fn play_unit_now(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		unit: UnitRef,
		kind: i32,
	) {
		gs.units[unit].animation.status.set_required_animation(kind);
		self.run_frame(gs, es);
		for _ in 0..5 {
			if gs.units[unit].animation.status.current_animation == kind {
				break;
			}
			self.run_frame(gs, es);
		}
		if gs.units[unit].animation.status.current_animation != kind {
			return;
		}
		gs.units[unit].animation.started = 0;
		for _ in 0..400 {
			let animation = &gs.units[unit].animation;
			let Some(art) = animation.info else {
				return;
			};
			let count = es.unit_type_arts[art].anim_length(animation.status.current_animation);
			if animation.status.current_animation == Animation::IDLE {
				return;
			}
			let last = if animation.status.current_animation == Animation::FORTIFY {
				count - 1
			} else {
				count
			} - 1;
			self.run_frame(gs, es);
			let animation = &gs.units[unit].animation;
			if animation.info.is_none() || animation.frame >= last || animation.started != 0 {
				return;
			}
			let (x, y) = (gs.units[unit].x, gs.units[unit].y);
			if !gs.scenario.map.in_bounds(x, y) {
				return;
			}
		}
	}

	/// The aerial view's city: none, as no city view is open.
	pub fn no_aerial_city() -> Option<CityRef> {
		None
	}
}

impl ConsoleRender {
	/// ConsoleRender::add_moving_unit: the unit added to the units whose moves it
	/// animates, while it has room: their count.
	pub fn add_moving_unit(&mut self, unit: UnitRef) -> i32 {
		if self.moving.len() < MOST_MOVING {
			self.moving.push(unit);
		}
		self.moving.len() as i32
	}

	/// ConsoleRender::remove_moving_unit: the unit out of the moving units.
	pub fn remove_moving_unit(&mut self, unit: UnitRef) {
		if let Some(i) = self.moving.iter().position(|&m| m == unit) {
			self.moving.remove(i);
		}
	}
}
