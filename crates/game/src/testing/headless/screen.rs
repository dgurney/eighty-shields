//! The main screen's view of the map and its animator's lists of units, as
//! far as the rules read them or they write the game's units: the interface's
//! MainScreen view (`civ3_ui::main::main_screen_view`), its unit_at
//! (`civ3_ui::map::map_view`) and watches_unit_at, and the Animator's moving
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
use civ3_engine::animation::{Animation, AnimationRef, AnimationSummary};
use civ3_engine::state::EngineState;

use crate::biq::unit_type::UnitType;
use crate::city::CityRef;
use crate::fighter::Fighter;
use crate::map::wrap_coord;
use crate::net::multiplayer::is_multiplayer;
use crate::player::Player;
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
pub struct Animator {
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
	/// The counter's reading at the last frame (Animator::last).
	pub last: i64,
	/// The presenter's deadline of the window's blits, on the virtual
	/// clock.
	pub blit_deadline: u64,
}

/// Room for the units it animates or draws.
const most_moving: usize = 0x200;
const most_timers: usize = 0x3ff;

/// The debug bits: everything shown (8), which a network game clears with 4.
const network_cleared: u32 = 0x0c;
const reveal_all: u32 = 0x08;

/// The zoom's tile, in pixels: 0x80 wide and 0x40 high, half as much zoomed
/// out.
fn tile_width(gs: &GameState) -> i32 {
	if gs.scenario.map.zoomed(gs) {
		0x40
	} else {
		0x80
	}
}
fn tile_height(gs: &GameState) -> i32 {
	if gs.scenario.map.zoomed(gs) {
		0x20
	} else {
		0x40
	}
}

impl Headless {
	fn view(&self, at: usize) -> i32 {
		self.console.dword(at)
	}

	/// MainScreen::tile_on_screen: whether (x, y) is within the tiles shown,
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
		let mut left = map.wrap_x(self.view(console::screen_tile_left) + margin_x);
		let right = map.wrap_x(self.view(console::screen_tile_right) - margin_x);
		let mut top = map.wrap_y(self.view(console::screen_tile_top) + margin_y);
		let bottom = map.wrap_y(self.view(console::screen_tile_bottom) - margin_y);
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
			wraps & crate::map::Map::wraps_x != 0,
			&mut left,
			right,
			x,
			width,
		);
		let ty = across(
			wraps & crate::map::Map::wraps_y != 0,
			&mut top,
			bottom,
			y,
			height,
		);
		tx > left && tx < right && ty > top && ty < bottom
	}

	/// MainScreen::center_on: the view scrolled to put (x, y) in the middle
	/// of the map's area; the city screen, which would keep it in a network
	/// game, is never shown here.
	pub fn view_center_on(&mut self, gs: &GameState, x: i32, y: i32, force: i32) {
		let mut x = x;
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
		let r = &gs.scenario.map.renderer;
		let (w, h) = (r.area_right - r.area_left, r.area_bottom - r.area_top);
		self.view_scroll_to(gs, px - w / 2, py - h / 2, force != 0);
	}

	/// MainScreen::scroll_to: the view's scroll, kept on the map (rounded
	/// where it wraps, else within half a tile of its edges, or with the
	/// flag 4 from 0 to its edge); where it moved, or forced, the tiles
	/// shown anew, one more around, and the map to be drawn anew.
	pub fn view_scroll_to(&mut self, gs: &GameState, px: i32, py: i32, force: bool) {
		let old = (self.view(console::scroll_x), self.view(console::scroll_y));
		let (mut sx, mut sy) = (px, py);
		let map = &gs.scenario.map;
		let r = &map.renderer;
		let (left, top, right, bottom) = (r.area_left, r.area_top, r.area_right, r.area_bottom);
		let map_width = (tile_width(gs) / 2) * map.width;
		let map_height = (tile_height(gs) / 2) * map.height;
		let view_height = bottom - top;
		let wraps = map.wrap_flags;
		if wraps & crate::map::Map::wraps_x == 0 {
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
		if wraps & crate::map::Map::wraps_y != 0 {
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
		self.console.set_dword(console::scroll_x, sx);
		self.console.set_dword(console::scroll_y, sy);
		if !force && old == (sx, sy) {
			return;
		}
		let (tw, th) = (tile_width(gs) / 2, tile_height(gs) / 2);
		self.console
			.set_dword(console::screen_tile_left, (left + sx) / tw - 1);
		self.console
			.set_dword(console::screen_tile_right, (right + sx) / tw + 1);
		self.animator.map_redraw = true;
		self.console
			.set_dword(console::screen_tile_top, (top + sy) / th - 1);
		self.console
			.set_dword(console::screen_tile_bottom, (bottom + sy) / th + 1);
	}

	/// MainScreen::extend_dirty: each bound of the dirty area becomes x or
	/// y where it is -1 (none yet), else the lesser or the greater.
	pub fn view_extend_dirty(&mut self, x: i32, y: i32) {
		let mut extend = |k: usize, v: i32, least: bool| {
			let at = console::dirty_area + 4 * k;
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

	/// MainScreen::watches_unit_at: whether the screen's player sees the
	/// tile (by any of its visible masks or its reconnaissance) or owns the
	/// unit.
	pub fn view_watches(&self, gs: &GameState, x: i32, y: i32, u: UnitRef) -> bool {
		let t = &gs.tiles[crate::state::map::tile_at(gs, x, y)];
		let seen = t.visible[0] | t.visible[1] | t.visible[2] | t.visible_by_recon;
		let screen = self.screen_player_of();
		let id = player(gs, screen as u32).id as u32;
		seen & 1u32.wrapping_shl(id & 31) != 0 || gs.units[u].owner == screen
	}

	fn screen_player_of(&self) -> i32 {
		self.console.dword(console::screen_player)
	}

	/// MainScreen::unit_at: the unit the screen shows on (x, y) but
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
		let mut next = 0;
		let (width, height) = (gs.scenario.map.width, gs.scenario.map.height);
		if x < 0 || x >= width || y < 0 || y >= height {
			return None;
		}
		let index = |gs: &GameState| {
			((((gs.scenario.map.width >> 1) as u32).wrapping_mul(y as u32)
				+ ((x as u32 & 0xffff) >> 1))
				& 0xffff) as i32
		};
		// The best defender of each class: land, sea and air.
		let mut best: [Option<UnitRef>; 3] = [None; 3];
		let mut strength_of = [0i32; 3];
		let screen = self.screen_player_of();
		if gs.scenario.map.in_bounds(x, y) {
			let tile = gs.scenario.map.tile(gs, index(gs));
			let mut stack = Stack { next: &mut next };
			let mut id = stack.first(gs, tile);
			while id != -1 {
				let found = find_unit(gs, id);
				let step = |gs: &GameState, stack: &mut Stack<'_>| stack.after(gs);
				let Some(u) = found.filter(|&u| Some(u) != except) else {
					id = step(gs, &mut stack);
					continue;
				};
				if Unit::containing_army(gs, u).is_some()
					|| (gs.units[u].group_move != 0 && gs.units[u].has_escorters())
				{
					id = step(gs, &mut stack);
					continue;
				}
				let unit = &gs.units[u];
				// One that moves or fights [guess] is the one shown.
				if unit.unknown_24e != 0 || unit.unknown_1dc != 0 || unit.moving != 0 {
					return Some(u);
				}
				let kind = unit.animation.kind;
				if !Unit::is_visible_to(gs, u, screen, 1) {
					if is_multiplayer(gs) {
						gs.game.debug_bits &= !0x0c;
					}
					if gs.game.debug_bits & 8 != 8 && kind != 3 && kind != 4 && kind != 6 {
						id = step(gs, &mut stack);
						continue;
					}
				}
				let unit = &gs.units[u];
				if (3..=6).contains(&kind) || kind == 9 {
					return Some(u);
				}
				if Some(u) == self.current_unit && unit.owner == screen && unit.automated == 0 {
					return Some(u);
				}
				if unit.container != -1 {
					id = step(gs, &mut stack);
					continue;
				}
				let hp = (Unit::max_hit_points(gs, u) - gs.units[u].damage).clamp(0, 9999);
				// Its defence with its fortification's bonus, by its hit points.
				let mut bonus = 0;
				let r#type = gs.units[u].r#type;
				let class = scenario::unit_type(gs, r#type).unit_class;
				if let Some(army) = Unit::containing_army(gs, u) {
					bonus = Unit::fortification_bonus(gs, army);
				} else if class == UnitType::land {
					let unit = &gs.units[u];
					let i = ((((gs.scenario.map.width >> 1) as u32).wrapping_mul(unit.y as u32)
						+ ((unit.x as u32 & 0xffff) >> 1))
						& 0xffff) as i32;
					let t = gs.scenario.map.tile(gs, i);
					if gs.tiles[t].is_water() == 0 && unit.state == Unit::fortified {
						let left = Unit::max_move_points(gs, u) - gs.units[u].moves_used;
						if left.clamp(0, 9999) > 0 {
							bonus = gs.scenario.rules.fortification_defence_bonus;
						}
					}
				}
				let strength = ((Unit::defence_strength(gs, u) as u32)
					.wrapping_mul((bonus + 100) as u32)
					.wrapping_mul(hp as u32) as i32)
					/ 100;
				if (0..=2).contains(&class) {
					let c = class as usize;
					if Fighter::prefer_defender(gs, u, strength, best[c], strength_of[c], false) {
						strength_of[c] = strength;
						best[c] = Some(u);
					}
				}
				id = step(gs, &mut stack);
			}
		}
		let [land, sea, air] = best;
		let tile = gs.scenario.map.tile(gs, index(gs));
		if gs.tiles[tile].is_water() != 0 {
			return sea.or(air).or(land);
		}
		land.or(sea).or(air)
	}

	/// The animator's unit_seen_by: whether `player` sees the unit at (x, y):
	/// where the game shows everything, else where the tile is seen by the
	/// player, else where it has the owner's military map.
	fn unit_seen_by(gs: &mut GameState, u: UnitRef, player_id: i32, x: i32, y: i32) -> bool {
		if is_multiplayer(gs) {
			gs.game.debug_bits &= !network_cleared;
		}
		if gs.game.debug_bits & reveal_all == reveal_all {
			return true;
		}
		let (x, y) = (
			if x == -1 { gs.units[u].x } else { x },
			if y == -1 { gs.units[u].y } else { y },
		);
		let map = &gs.scenario.map;
		let index = ((((map.width >> 1) as u32).wrapping_mul(y as u32)
			+ ((x as u32 & 0xffff) >> 1))
			& 0xffff) as i32;
		let t = &gs.tiles[map.tile(gs, index)];
		let seen = t.visible[0] | t.visible[1] | t.visible[2] | t.visible_by_recon;
		let viewer = player(gs, player_id as u32);
		if seen & 1u32.wrapping_shl(viewer.id as u32 & 31) != 0 {
			return true;
		}
		viewer.contact[gs.units[u].owner as usize] & Player::military_map != 0
	}

	/// Animator::collect_units: the units it drew last let go, then each
	/// unit the screen shows on the tiles shown that the screen's player
	/// sees (with the one under a moving or fighting one, where seen), then
	/// the battle's living units.
	pub fn collect_units_now(&mut self, gs: &mut GameState) {
		for &u in &self.animator.timers {
			if let Some(unit) = gs.units.get_mut(u) {
				unit.unknown_24d = 0;
				if unit.animation.holds_art != 0 {
					unit.animation.unknown_12c = 0;
				}
			}
		}
		if is_multiplayer(gs) {
			for id in 0..=gs.unit_list.last {
				if let Some(u) = find_unit(gs, id) {
					gs.units[u].unknown_24d = 0;
				}
			}
		}
		self.animator.timers.clear();
		let screen = self.screen_player_of();
		let (top, bottom) = (
			self.view(console::screen_tile_top),
			self.view(console::screen_tile_bottom),
		);
		let (left, right) = (
			self.view(console::screen_tile_left),
			self.view(console::screen_tile_right),
		);
		for y in top..=bottom {
			let mut x = right - 1;
			while x >= left {
				let (wx, wy) = (gs.scenario.map.wrap_x(x), gs.scenario.map.wrap_y(y));
				x -= 1;
				let map = &gs.scenario.map;
				if wx < 0 || wx >= map.width || wy < 0 || wy >= map.height || (wx ^ wy) & 1 != 0 {
					continue;
				}
				let Some(u) = self.unit_at(gs, wx, wy, None) else {
					continue;
				};
				if gs.units[u].spent != 0 {
					continue;
				}
				if gs.units[u].unknown_24f == 0
					&& gs.units[u].unknown_24e == 0
					&& !Self::unit_seen_by(gs, u, screen, wx, wy)
				{
					continue;
				}
				if self.animator.timers.len() >= most_timers {
					continue;
				}
				if is_multiplayer(gs) && gs.units[u].unknown_250 != 0 {
					continue;
				}
				// The unit shown under a moving or fighting one, out of any
				// container, where the screen's player sees its tile or has
				// its owner's military map, or everything is shown.
				if gs.units[u].moving != 0 || gs.units[u].unknown_24e != 0 {
					let under = self.unit_at(gs, wx, wy, Some(u));
					if let Some(under) = under
						&& gs.units[under].container == -1
					{
						if is_multiplayer(gs) {
							gs.game.debug_bits &= !network_cleared;
						}
						let mut shown = gs.game.debug_bits & reveal_all == reveal_all;
						if !shown {
							let (tx, ty) = (wx, wy);
							let owner = gs.units[under].owner;
							shown = Player::sees_tile(gs, screen, tx, ty)
								|| player(gs, screen as u32).contact[owner as usize]
									& Player::military_map
									!= 0;
						}
						if shown {
							self.animator.timers.push(under);
							gs.units[under].unknown_24d = 1;
						}
					}
				}
				gs.units[u].unknown_24d = 1;
				if gs.units[u].unknown_24e == 0 {
					self.animator.timers.push(u);
				}
			}
		}
		for i in 0..self.animator.battle_units.len() {
			let b = self.animator.battle_units[i];
			if gs.units.get(b).is_some_and(|b| b.id >= 0) {
				self.animator.timers.push(b);
			}
		}
	}

	/// Animator::end_moves: of the units whose moves it animates, one whose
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
			if AnimationSummary::complete(&gs.units[u].animation) {
				unit_set_moving(&mut Cx { gs, es, ui: self }, u, 0);
				let (x, y) = (gs.units[u].x, gs.units[u].y);
				if let Some(shown) = self.unit_at(gs, x, y, None) {
					gs.units[shown].animation.unknown_12c |= 1;
				}
			} else if gs.units[u].unknown_24d == 0
				&& (gs.units[u].unknown_24e == 0 || is_multiplayer(gs))
			{
				let army = Unit::containing_army(gs, u);
				if army.is_none_or(|army| gs.units[army].unknown_24d == 0) {
					// Its arrival, and the debugger's "DRAW ERROR: Focus not
					// on moving unit!".
					AnimationSummary::arrive(&mut gs.units[u].animation);
				}
			}
		}
	}

	/// Animator::update, without its drawing: nothing where the screen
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
		let a = &mut self.animator;
		if !self.turn_waiting && !a.map_redraw && a.moving.is_empty() && !a.animating {
			return;
		}
		let (sx, sy) = (self.view(console::scroll_x), self.view(console::scroll_y));
		let a = &mut self.animator;
		let mut drawn = false;
		if !a.map_redraw && a.scroll_x == sx && a.scroll_y == sy {
			if a.sight_redraw {
				a.sight_redraw = false;
				drawn = true;
			}
		} else {
			a.scroll_x = sx;
			a.scroll_y = sy;
			a.map_redraw = false;
			a.sight_redraw = false;
			drawn = true;
		}
		if a.frames == 0 || drawn {
			self.collect_units_now(gs);
		}
		self.animator
			.timers
			.retain(|&t| gs.units.get(t).is_some_and(|u| u.id >= 0));
		self.step_animations(gs, es, elapsed);
		self.present();
		let a = &mut self.animator;
		a.frames = if a.frames == 7 { 0 } else { a.frames + 1 };
		a.last = now;
	}

	/// UnitArt::step_animations: the step's seconds (the default step's
	/// for more than half a second), then each unit it draws whose art is
	/// held, and the best defender of each living army among them (or the
	/// army's defender forgotten where the list has none holding its art).
	fn step_animations(&mut self, gs: &mut GameState, es: &mut EngineState, seconds: f32) {
		let half = civ3_base::literals::source::float_half.get();
		let step = if !(f64::from(seconds) > f64::from(*half)) {
			F32::new(seconds)
		} else {
			es.unit_art.default_step
		};
		let current_unit = self.current_unit;
		let update = |gs: &mut GameState, es: &mut EngineState, u: UnitRef| {
			Step {
				gs,
				es,
				u,
				current_unit,
			}
			.update(step);
		};
		for i in 0..self.animator.timers.len() {
			let u = self.animator.timers[i];
			if gs.units[u].id < 0 {
				continue;
			}
			if gs.units[u].animation.holds_art != 0 {
				update(gs, es, u);
			}
			if !Unit::has_ability(gs, u, UnitType::army as i32) {
				continue;
			}
			if Unit::max_hit_points(gs, u) - gs.units[u].damage <= 0 {
				continue;
			}
			let top = gs.units[u].army_top_defender;
			if top == -1 || top < 0 || top > gs.unit_list.last {
				continue;
			}
			match find_unit(gs, top) {
				Some(d) if gs.units[d].animation.holds_art != 0 => update(gs, es, d),
				_ => gs.units[u].army_top_defender = -1,
			}
		}
	}

	/// The window presented: the presenter charges a whole window's blit,
	/// a period of the update rate, to the virtual clock, the work since
	/// the last blit paying down its deadline.
	fn present(&mut self) {
		let rate = civ3_io::config::current().update_rate.max(1) as u64;
		let cost = 1_000_000 / rate;
		let now = civ3_core::clock::now_us();
		let deadline = &mut self.animator.blit_deadline;
		*deadline = (*deadline + cost).max(now);
		civ3_core::clock::advance_us(*deadline - now);
	}

	/// A frame where the animator runs (Animator::run): the moves' ends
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

	/// Animator::wait: frames for `ms` milliseconds of the counter, at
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

	/// Animator::forget_unit: a unit it draws let go (its animation's
	/// fields cleared), out of the units it draws and the battle's.
	pub fn forget_unit_now(&mut self, gs: &mut GameState, u: UnitRef) {
		let Some(i) = self.animator.timers.iter().position(|&t| t == u) else {
			return;
		};
		if let Some(unit) = gs.units.get_mut(u) {
			unit.unknown_24d = 0;
			unit.animation.unknown_12c = 0;
		}
		self.animator.timers.remove(i);
		if let Some(j) = self.animator.battle_units.iter().position(|&b| b == u) {
			self.animator.battle_units.remove(j);
		}
	}

	/// Animator::reset, as a game's units end: its lists of units and
	/// animations emptied and its flags cleared (the fields it clears are
	/// the ending units'); its view, frames' count and clock stay.
	pub fn reset_animator(&mut self) {
		let a = &mut self.animator;
		a.moving.clear();
		a.timers.clear();
		a.battle_units.clear();
		a.battle_effects.clear();
		a.animating = false;
		a.battle_shown = 0;
		a.map_redraw = false;
		a.sight_redraw = false;
		a.keep_cursor = false;
		a.shaking = false;
	}

	/// Animator::play_unit: the kind queued and a frame; where the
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
		u: UnitRef,
		kind: i32,
	) {
		gs.units[u].animation.queued_kind = kind;
		self.run_frame(gs, es);
		if gs.units[u].animation.kind != kind {
			let mut tries = 0;
			loop {
				self.run_frame(gs, es);
				if gs.units[u].animation.kind == kind {
					break;
				}
				tries += 1;
				if tries >= 5 {
					return;
				}
			}
		}
		gs.units[u].animation.started = 0;
		let mut frames = 0;
		loop {
			let a = &gs.units[u].animation;
			let Some(art) = a.info else {
				return;
			};
			let count = es.unit_type_arts[art].frame_count(a.kind);
			if a.kind == Animation::idle {
				return;
			}
			let last = if a.kind == Animation::fortify {
				count - 1
			} else {
				count
			} - 1;
			self.run_frame(gs, es);
			frames += 1;
			let a = &gs.units[u].animation;
			if a.info.is_none() || a.frame >= last || a.started != 0 || frames >= 400 {
				return;
			}
			let (x, y) = (gs.units[u].x, gs.units[u].y);
			let map = &gs.scenario.map;
			if x < 0 || x >= map.width || y < 0 || y >= map.height {
				return;
			}
		}
	}

	/// The aerial view's city: none, as no city view is open.
	pub fn no_aerial_city() -> Option<CityRef> {
		None
	}
}

impl Animator {
	/// Animator::add_moving: the unit added to the units whose moves it
	/// animates, while it has room: their count.
	pub fn add_moving(&mut self, u: UnitRef) -> i32 {
		if self.moving.len() < most_moving {
			self.moving.push(u);
		}
		self.moving.len() as i32
	}

	/// Animator::drop_unit: the unit out of the moving units.
	pub fn drop_moving(&mut self, u: UnitRef) {
		if let Some(i) = self.moving.iter().position(|&m| m == u) {
			self.moving.remove(i);
		}
	}
}
