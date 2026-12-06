//! City production orders, the build queue, and the governor's settings.

use crate::city::{City, CityOrder, CityRef, cities};
use crate::player::Player;
use crate::state::{Cx, GameState};

fn queue_room(v: i32) -> i32 {
	v.clamp(0, City::queue_capacity)
}

/// The queue's entry `i`; one past the nine, which a queue count past nine
/// from an edited save reaches, is none, where the original reads the
/// city's fields after the queue.
fn entry(city: &City, i: i32) -> CityOrder {
	city.queue
		.get(i as u32 as usize)
		.copied()
		.unwrap_or_default()
}

/// Entry `from` copied to `to`, which is always a row of the queue.
fn copy_entry(city: &mut City, to: i32, from: i32) {
	let from = entry(city, from);
	city.queue[to as usize].r#type = from.r#type;
	city.queue[to as usize].id = from.id;
}

/// Whether `index` is a row of the queue.
fn in_queue(index: i32) -> bool {
	(0..City::queue_capacity).contains(&index)
}

impl City {
	/// Its order's type and id into the pointers that are not null.
	pub fn get_order(&self, r#type: Option<&mut i32>, id: Option<&mut i32>) {
		if let Some(t) = r#type {
			*t = self.order.r#type;
		}
		if let Some(i) = id {
			*i = self.order.id;
		}
	}

	/// The shields of `extra_shields` that go toward an improvement.
	pub fn order_extra_shields(&mut self) -> i32 {
		if self.order.r#type == City::improvement {
			self.extra_shields
		} else {
			0
		}
	}

	/// The shields toward its order, at least 0.
	pub fn shields_toward_order(&mut self) -> i32 {
		((self.shields as u32).wrapping_add(self.order_extra_shields() as u32) as i32).max(0)
	}

	/// What its order costs its owner (nothing for none). Unchecked saves
	/// can supply an unknown order kind (CityBase::read, 0x004bbed0), which
	/// costs nothing.
	pub fn order_cost(gs: &mut GameState, city: CityRef) -> i32 {
		let c = &gs.cities[city];
		let (id, owner) = (c.order.id, i32::from(c.owner));
		match c.order.r#type {
			City::nothing => 0,
			City::improvement => Player::improvement_cost(gs, owner, id, false),
			City::unit => Player::unit_cost(gs, owner, id, false),
			_ => 0,
		}
	}

	/// The turns an order takes at its production.
	pub fn order_turns(
		gs: &mut GameState,
		city: CityRef,
		order: &mut CityOrder,
		use_stored: bool,
	) -> i32 {
		let o = *order;
		City::turns_to_build(gs, city, o.r#type, o.id, use_stored)
	}

	/// The city screen opened on it, `opener` passed on.
	pub fn zoom_to(cx: &mut Cx<'_>, city: CityRef, opener: i32) {
		cx.ui.open_city(cx.gs, cx.es, city, opener);
	}

	/// An entry of its queue set (op 1, the count grown where it is at or
	/// past it) or removed (op 0); removing at index == queue_count is a
	/// no-op.
	///
	/// A row outside the queue's nine, which another machine's message can
	/// give, puts nothing, and a remove at one below 0 removes nothing,
	/// where the original writes and reads before or past the queue.
	pub fn queue_set(&mut self, r#type: i32, id: i32, index: i32, op: i32) {
		let city = self;
		if op == cities::queue_remove {
			if city.queue_count == index || index < 0 {
				return;
			}
			city.queue_count = queue_room(city.queue_count - 1);
			let mut i = index;
			while i < city.queue_count {
				copy_entry(city, i, i + 1);
				i += 1;
			}
		} else if op == cities::queue_put {
			if !in_queue(index) {
				return;
			}
			city.queue[index as usize].r#type = r#type;
			city.queue[index as usize].id = id;
			if index >= city.queue_count {
				city.queue_count = queue_room(city.queue_count + 1);
			}
		}
	}

	/// The next order of its queue that it can build, taken off the queue
	/// with those before it that it cannot, set as its production; whether
	/// there was one.
	pub fn next_in_queue(cx: &mut Cx<'_>, city: CityRef) -> bool {
		if cx.gs.cities[city].queue_count == 0 {
			return false;
		}
		let mut found = false;
		let (mut r#type, mut id);
		loop {
			let c = &mut cx.gs.cities[city];
			r#type = c.queue[0].r#type;
			id = c.queue[0].id;
			c.queue_count = queue_room(c.queue_count - 1);
			for i in 0..c.queue_count {
				copy_entry(c, i, i + 1);
			}
			if r#type == City::improvement {
				found = City::can_build_improvement(cx.gs, city, id, 1);
			} else if r#type == City::unit {
				found = City::can_build_unit(cx.gs, city, id, true, 1, 0);
			}
			if cx.gs.cities[city].queue_count == 0 || found {
				break;
			}
		}
		if found {
			City::set_production(cx, city, r#type, id, 1);
		}
		found
	}

	/// Whether its queue holds (type, id) (0x004b31e0).
	pub fn queue_has(&mut self, r#type: i32, id: i32) -> bool {
		(0..self.queue_count).any(|k| {
			let e = entry(self, k);
			e.r#type == r#type && e.id == id
		})
	}

	/// (type, id) added to its queue: appended at index -1; inserting shifts
	/// later entries down and drops the last if full.
	///
	/// A row below -1, which another machine's message can give, adds
	/// nothing, where the original moves and writes entries before the
	/// queue.
	pub fn queue_add(&mut self, r#type: i32, id: i32, mut index: i32, insert: bool) -> bool {
		let city = self;
		if index == -1 {
			index = city.queue_count;
		}
		if index < 0 {
			return false;
		}
		if index >= City::queue_capacity {
			if !insert {
				return false;
			}
			index = City::queue_capacity - 1;
		} else if index < city.queue_count {
			if !insert {
				return false;
			}
			let last = if city.queue_count >= City::queue_capacity {
				City::queue_capacity - 1
			} else {
				city.queue_count
			};
			let mut k = last;
			while k > index {
				copy_entry(city, k, k - 1);
				k -= 1;
			}
		}
		city.queue_count = queue_room((city.queue_count as u32).wrapping_add(1) as i32);
		city.queue[index as usize].r#type = r#type;
		city.queue[index as usize].id = id;
		true
	}

	/// The rally point of its owner's cities on its landmass.
	pub fn set_landmass_rally(gs: &mut GameState, city: CityRef, x: i32, y: i32) {
		let landmass = |gs: &GameState, k: CityRef| {
			let m = &gs.scenario.map;
			let c = &gs.cities[k];
			let index = (((m.width >> 1) as u32).wrapping_mul(i32::from(c.y) as u32)
				+ ((i32::from(c.x) as u32 & 0xFFFF) >> 1))
				& 0xFFFF;
			gs.tiles[m.tile(gs, index as i32)].landmass_of()
		};
		let land = landmass(gs, city);
		let owner = gs.cities[city].owner;
		let mut i = 0;
		while i <= gs.city_list.last {
			if let Some(other) = gs.city_list.object(i)
				&& gs.cities[other].owner == owner
				&& landmass(gs, other) == land
			{
				let o = &mut gs.cities[other];
				o.rally_x = i32::from(x as i16);
				o.rally_y = i32::from(y as i16);
			}
			i += 1;
		}
	}

	/// Its governor's settings and kinds of builds, set and read.
	pub fn set_governor(&mut self, settings: u32) -> u32 {
		self.governor = settings;
		settings
	}

	pub fn get_governor(&self) -> u32 {
		self.governor
	}

	pub fn set_build_never(&mut self, settings: u32) -> u32 {
		self.build_never = settings;
		settings
	}

	pub fn get_build_never(&self) -> u32 {
		self.build_never
	}

	pub fn set_build_often(&mut self, settings: u32) -> u32 {
		self.build_often = settings;
		settings
	}

	pub fn get_build_often(&self) -> u32 {
		self.build_often
	}
}

/// The AI strategies a player's units in production count by: the first
/// 20.
const strategies: u32 = 20;

/// Whether a unit type is of AI strategy `s`. A type past the scenario's, a
/// city's order from an edited save, is of none, where the original reads
/// past the records.
fn of_strategy(gs: &GameState, r#type: i32, s: u32) -> bool {
	gs.scenario
		.unit_types
		.as_deref()
		.and_then(|t| t.get(r#type as u32 as usize))
		.is_some_and(|t| t.ai_strategies & (1u32 << s) != 0)
}

impl Player {
	/// Its units in production by AI strategy (units_in_production), of the
	/// first 20 strategies: those of a unit type added `count` to.
	pub fn add_unit_strategies(gs: &mut GameState, player: i32, r#type: i32, count: i32) {
		for s in 0..strategies {
			if of_strategy(gs, r#type, s) {
				let n = &mut gs.players[player as u32 as usize].units_in_production[s as usize];
				*n = (i32::from(*n) + count) as i16;
			}
		}
	}

	/// The same taken from, at least 0.
	pub fn remove_unit_strategies(gs: &mut GameState, player: i32, r#type: i32, count: i32) {
		for s in 0..strategies {
			if !of_strategy(gs, r#type, s) {
				continue;
			}
			let n = &mut gs.players[player as u32 as usize].units_in_production[s as usize];
			let left = (i32::from(*n) as u32).wrapping_sub(count as u32) as i32;
			*n = left.max(0) as i16;
		}
	}
}
