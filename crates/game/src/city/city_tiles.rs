//! A city's citizens at work, the tiles of its area they work, its
//! specialists, the food they eat, and a new citizen in its list.
//!
//! The original inlines the food its citizens eat in each of these, and
//! the tiles' index as tile_at's. neighbor_offset's offsets are locals
//! whose addresses it passes, or an argument's slot it has read, which stay
//! locals here.

use civ3_base::Arena;

use crate::city::{Citizen, CitizenRef, City, CityRef};
use crate::id_list::{CitizensList, IdSlot};
use crate::map::Map;
use crate::map::map::neighbor_offset;
use crate::player::Player;
use crate::state::{GameState, map, scenario};

// The yields a tile gives (food, shields and commerce), and the slots a
// citizens' list starts with.
const yield_kinds: i32 = 3;
const first_capacity: i32 = 100;

fn default_citizen(gs: &GameState) -> i32 {
	gs.scenario.default_citizen
}

/// The n-th tile around the city, through neighbor_offset into `dx` and
/// `dy`, wrapped by the map's wrap_x and wrap_y.
fn around(gs: &GameState, dx: &mut i32, dy: &mut i32, n: i32, city: CityRef) -> (i32, i32) {
	neighbor_offset(n, dx, dy);
	let m = &gs.scenario.map;
	let c = &gs.cities[city];
	(
		m.wrap_x(i32::from(c.x) + *dx),
		m.wrap_y(i32::from(c.y) + *dy),
	)
}

/// Its tiles' yields with those of (x, y) added or taken.
fn add_yields(gs: &mut GameState, city: CityRef, x: i32, y: i32, add: bool) {
	for k in 0..yield_kinds {
		let v = City::tile_yield_at(gs, city, k, x, y);
		let had = gs.cities[city].tile_yields[k as usize];
		gs.cities[city].tile_yields[k as usize] = if add { had + v } else { had - v };
	}
}

/// A specialist made a worker of the scenario's default citizen, its tile
/// none, and the city's count of specialists one less, at least 0.
fn unspecialize(gs: &mut GameState, city: CityRef, z: CitizenRef) {
	let worker = default_citizen(gs);
	let c = &mut gs.citizens[z];
	c.worker_type = worker;
	c.tile = 0;
	let p = &mut gs.cities[city].population;
	let left = p.specialists - 1;
	p.specialists = if left < 0 { 0 } else { left };
}

/// In disorder its people eat what its tiles yield; else the food per
/// citizen of those that do not resist, which the original counts inline.
pub(crate) fn eat(gs: &mut GameState, city: CityRef) {
	let per = gs.scenario.rules.food_per_citizen;
	let c = &gs.cities[city];
	let eaten = if c.status & City::civil_disorder != 0 {
		c.tile_yields[0]
	} else {
		let mut resisting = 0;
		let mut i = 0;
		while i <= c.citizens.last {
			if let Some(z) = c.citizens.object(i)
				&& gs.citizens[z].status != 0
			{
				resisting += 1;
			}
			i += 1;
		}
		let eating = c.population.size - resisting;
		(eating as u32).wrapping_mul(per as u32) as i32
	};
	let c = &mut gs.cities[city];
	c.yields[City::food_eaten as usize] = eaten;
	c.yields[City::food_surplus as usize] = c.tile_yields[0] - c.yields[City::food_eaten as usize];
}

/// The food it eats and its yields anew.
pub(crate) fn food_and_yields(gs: &mut GameState, city: CityRef) {
	eat(gs, city);
	City::recompute_production(gs, city);
	City::recompute_commerce(gs, city);
	City::recompute_happiness(gs, city);
}

/// Its citizen of slot `i` that is a worker: one that does not resist and
/// is no specialist.
fn worker(gs: &GameState, city: CityRef, i: i32) -> Option<CitizenRef> {
	let z = gs.cities[city].citizens.object(i)?;
	(gs.citizens[z].status == 0 && !Citizen::is_specialist(gs, z)).then_some(z)
}

impl CitizensList {
	/// The list made with 100 free slots where it has none, its slots
	/// doubled where all are taken, and a new citizen, constructed as the
	/// CITY record's read constructs one, put in its first free slot or after
	/// its last, its slot into `id` unless that is null.
	pub fn add(
		&mut self,
		citizens: &mut Arena<Citizen>,
		id: Option<&mut i32>,
	) -> Option<CitizenRef> {
		let list = &mut self.0;
		if list.slots.is_none() {
			list.capacity = first_capacity;
			list.slots = Some(vec![IdSlot::EMPTY; first_capacity as usize]);
			list.free_head = -1;
			list.free_count = 0;
			list.last = -1;
		}
		let had = list.capacity;
		if list.last == had - 1 && list.free_count == 0 {
			list.grow();
		}
		let at;
		if list.free_count > 0 {
			at = list.free_head;
			list.free_count -= 1;
			list.free_head =
				list.slots.as_ref().expect("the list's slots, made above")[at as usize].next_free;
		} else {
			list.last += 1;
			at = list.last;
		}
		let z = citizens.insert(Citizen::default());
		citizens[z] = Citizen::new(z);
		let slot = &mut list.slots.as_mut().expect("the list's slots, made above")[at as usize];
		slot.item = Some(z);
		slot.next_free = -1;
		if let Some(id) = id {
			*id = at;
		}
		Some(z)
	}
}

impl Citizen {
	/// A new citizen's fields: its slot, city and race, the turn, a draw of
	/// two (kept in unknown_12c), the default citizen's kind, content,
	/// working nothing and of no other owner.
	pub fn init(gs: &mut GameState, citizen: CitizenRef, index: i32, city_id: i32, race: i32) {
		let turn = gs.game.turn;
		let draw = gs.game.random.draw(2) & 0xFFFF;
		let worker = default_citizen(gs);
		let z = &mut gs.citizens[citizen];
		z.race_turn = turn;
		z.index = index;
		z.city_id = city_id;
		z.race = race;
		z.unknown_12c = draw;
		z.worker_type = worker;
		z.status = 0;
		z.tile = 0;
		z.mood = Citizen::content;
		z.owner_race = -1;
		z.owner_turn = -1;
	}
}

impl City {
	/// Its tiles' yields with those of the n-th tile around it added or
	/// taken. The offsets are locals of the frame.
	pub fn add_or_remove_tile_yield(gs: &mut GameState, city: CityRef, n: i32, add: bool) {
		let (mut dx, mut dy) = (0, 0);
		neighbor_offset(n, &mut dx, &mut dy);
		let m = &gs.scenario.map;
		let wrapped = |v: i32, size: i32, wraps: u32| {
			if m.wrap_flags & wraps == 0 {
				return v;
			}
			if v < 0 {
				v + size
			} else if v >= size {
				v - size
			} else {
				v
			}
		};
		let c = &gs.cities[city];
		let x = wrapped(i32::from(c.x) + dx, m.width, Map::wraps_x);
		let y = wrapped(i32::from(c.y) + dy, m.height, Map::wraps_y);
		if x < 0 || x >= m.width || y < 0 || y >= m.height {
			return;
		}
		add_yields(gs, city, x, y, add);
	}

	/// The food its citizens eat and the food over.
	pub fn update_food_consumption(gs: &mut GameState, city: CityRef) {
		eat(gs, city);
	}

	/// That and its production, commerce and happiness anew.
	pub fn recompute_food_and_yields(gs: &mut GameState, city: CityRef) {
		food_and_yields(gs, city);
	}

	/// Up to `count` specialists made workers again: the citizen of `first`
	/// first, where `count` is above 0, then the others from the list's end,
	/// while its count of specialists is not below 0; how many.
	pub fn reset_specialists(gs: &mut GameState, city: CityRef, count: i32, first: i32) -> i32 {
		let mut reset = 0;
		if count > 0
			&& first != -1
			&& let Some(z) = gs.cities[city].citizens.object(first)
			&& Citizen::is_specialist(gs, z)
		{
			unspecialize(gs, city, z);
			reset = 1;
		}
		let mut i = gs.cities[city].citizens.last;
		while i >= 0 {
			if reset >= count || gs.cities[city].population.specialists < 0 {
				break;
			}
			if let Some(z) = gs.cities[city].citizens.object(i)
				&& Citizen::is_specialist(gs, z)
			{
				unspecialize(gs, city, z);
				reset += 1;
			}
			i -= 1;
		}
		if reset > 0 {
			food_and_yields(gs, city);
		}
		reset
	}

	/// A worker that does not resist made a specialist of a kind (the best
	/// for -1) other than the default citizen, its tile let go of. The
	/// offsets are the kind's argument slot and a local of the frame.
	pub fn make_specialist(
		gs: &mut GameState,
		city: CityRef,
		z: Option<CitizenRef>,
		mut kind: i32,
	) -> bool {
		let mut result = 0;
		let mut kind_slot = kind;
		let Some(z) = z else {
			return false;
		};
		if gs.citizens[z].status != 0 || Citizen::is_specialist(gs, z) {
			return false;
		}
		if kind == -1 {
			kind = City::best_specialist(gs, city, 0);
		}
		if kind == default_citizen(gs) {
			return false;
		}
		gs.citizens[z].worker_type = kind;
		gs.citizens[z].mood = Citizen::specialist;
		let worked = i32::from(gs.citizens[z].tile);
		if worked != 0 {
			let (x, y) = around(gs, &mut kind_slot, &mut result, worked, city);
			if gs.scenario.map.in_bounds(x, y) {
				let t = map::tile_at(gs, x, y);
				gs.tiles[t].city_area = -1;
				City::add_or_remove_tile_yield(gs, city, worked, false);
			}
		}
		gs.citizens[z].tile = 0;
		gs.cities[city].population.specialists += 1;
		food_and_yields(gs, city);
		true
	}

	/// The kind of specialist whose yield `k` (0 luxury, 1 research, 2 tax:
	/// every caller's is 0) is the highest of those the owner has the tech
	/// of, the default citizen's to begin with, which wins ties and needs no
	/// tech.
	pub fn best_specialist(gs: &mut GameState, city: CityRef, k: i32) -> i32 {
		let yield_of = |gs: &GameState, kind: i32| {
			let citizen = scenario::record(&gs.scenario.citizens, kind);
			match k {
				0 => citizen.luxury,
				1 => citizen.research,
				2 => citizen.tax,
				_ => civ3_core::log::fatal(format_args!("a specialist's yield of kind {k}")),
			}
		};
		let first = default_citizen(gs);
		let mut best = first;
		let mut most = yield_of(gs, first);
		let owner = i32::from(gs.cities[city].owner);
		let mut kind = 0;
		while kind < gs.scenario.citizen_count {
			if kind != default_citizen(gs) {
				let tech = scenario::record(&gs.scenario.citizens, kind).required_tech;
				if Player::has_tech(gs, owner, tech) && yield_of(gs, kind) > most {
					most = yield_of(gs, kind);
					best = kind;
				}
			}
			kind += 1;
		}
		best
	}

	/// Whether a worker can be made a specialist: one that does not resist
	/// and is no specialist; with `any`, that is enough; else one that also
	/// works no tile, or the food of the tile the city gives up first (its
	/// slot worst_worked_tile) no more than its surplus, at least 0. The
	/// offsets are locals of the frame.
	pub fn can_add_specialist(gs: &mut GameState, city: CityRef, any: bool) -> bool {
		let last = gs.cities[city].citizens.last;
		let mut found = false;
		let mut i = 0;
		while i <= last && !found {
			found = worker(gs, city, i).is_some();
			i += 1;
		}
		if !found {
			return false;
		}
		if any {
			return true;
		}
		if last >= 0 {
			let mut idle = 0;
			for i in 0..=last {
				if let Some(z) = worker(gs, city, i)
					&& gs.citizens[z].tile == 0
				{
					idle += 1;
				}
			}
			if idle != 0 {
				return true;
			}
		}
		let worst = City::worst_worked_tile(gs, city);
		if worst == 0 {
			return false;
		}
		let (mut dx, mut dy) = (0, 0);
		neighbor_offset(worst, &mut dx, &mut dy);
		let m = &gs.scenario.map;
		let wraps = m.wrap_flags as u8;
		let c = &gs.cities[city];
		let mut y = i32::from(c.y) + dy;
		if u32::from(wraps) & Map::wraps_y != 0 {
			y = if y < 0 {
				m.height + y
			} else if y >= m.height {
				y - m.height
			} else {
				y
			};
		}
		let mut x = i32::from(c.x) + dx;
		if u32::from(wraps) & Map::wraps_x != 0 {
			x = if x < 0 {
				x + m.width
			} else if x >= m.width {
				x - m.width
			} else {
				x
			};
		}
		let surplus = c.yields[City::food_surplus as usize];
		City::tile_yield_at(gs, city, 0, x, y) <= if surplus > 0 { surplus } else { 0 }
	}

	/// Up to `count` workers that do not resist made specialists of `kind`
	/// (the best for -1, the first time; none for the default citizen): first
	/// those that work no tile; else, without `any`, those that work the tile
	/// the city gives up first (its slot worst_worked_tile, asked anew for
	/// each), whose tile is let go of. The food and yields anew if any was.
	/// The offsets are locals of the frame. Returns those made.
	pub fn add_specialists(
		gs: &mut GameState,
		city: CityRef,
		count: i32,
		any: bool,
		mut kind: i32,
	) -> i32 {
		let mut result = 0;
		let mut result_value = 0;
		let mut made = 0;
		if count <= 0 {
			return 0;
		}
		loop {
			let mut z = None;
			let mut i = 0;
			while i <= gs.cities[city].citizens.last && z.is_none() {
				if let Some(w) = worker(gs, city, i)
					&& gs.citizens[w].tile == 0
				{
					z = Some(w);
				}
				i += 1;
			}
			if z.is_none() {
				if any {
					break;
				}
				let worst = City::worst_worked_tile(gs, city) as u32;
				let mut i = 0;
				while i <= gs.cities[city].citizens.last && z.is_none() {
					if let Some(w) = worker(gs, city, i)
						&& u32::from(gs.citizens[w].tile) == worst
					{
						z = Some(w);
					}
					i += 1;
				}
			}
			let Some(z) = z else {
				break;
			};
			if kind == -1 {
				kind = City::best_specialist(gs, city, 0);
			}
			if kind == default_citizen(gs) {
				break;
			}
			gs.citizens[z].worker_type = kind;
			if kind != default_citizen(gs) {
				gs.citizens[z].mood = Citizen::specialist;
			}
			let worked = i32::from(gs.citizens[z].tile);
			if worked != 0 {
				let (x, y) = around(gs, &mut result, &mut result_value, worked, city);
				if gs.scenario.map.in_bounds(x, y) {
					let t = map::tile_at(gs, x, y);
					gs.tiles[t].city_area = -1;
					City::add_or_remove_tile_yield(gs, city, worked, false);
				}
			}
			gs.citizens[z].tile = 0;
			gs.cities[city].population.specialists += 1;
			made += 1;
			if made >= count {
				break;
			}
		}
		if made > 0 {
			food_and_yields(gs, city);
		}
		made
	}

	/// While a worker can be made a specialist and the city's unhappy
	/// citizens outnumber its happy ones, one is made an entertainer, the
	/// best specialist of luxury, until none can be.
	pub fn restore_order(gs: &mut GameState, city: CityRef) {
		while City::can_add_specialist(gs, city, false) {
			let happy = City::citizens_in_mood(gs, city, Citizen::happy);
			if City::citizens_in_mood(gs, city, Citizen::unhappy) <= happy {
				return;
			}
			let best = City::best_specialist(gs, city, 0);
			if City::add_specialists(gs, city, 1, false, best) == 0 {
				return;
			}
		}
	}

	/// The first worker that works no tile, resists not and is no
	/// specialist put to work the n-th tile (none for 0), which joins its
	/// area. The offsets are locals of the frame.
	pub fn start_working_tile(gs: &mut GameState, city: CityRef, n: i32) -> bool {
		let (mut result, mut result_value) = (0, 0);
		let (mut result_value_2, mut result_value_3) = (0, 0);
		let mut found = false;
		let mut i = 0;
		while i <= gs.cities[city].citizens.last && !found {
			let at = i;
			i += 1;
			let Some(z) = gs.cities[city].citizens.object(at) else {
				continue;
			};
			if gs.citizens[z].status != 0
				|| Citizen::is_specialist(gs, z)
				|| gs.citizens[z].tile != 0
			{
				continue;
			}
			found = true;
			gs.citizens[z].tile = n as u8;
			if n == 0 {
				continue;
			}
			let (x, y) = around(gs, &mut result, &mut result_value, n, city);
			if !gs.scenario.map.in_bounds(x, y) {
				continue;
			}
			let t = map::tile_at(gs, x, y);
			gs.tiles[t].city_area = gs.cities[city].id as i16;
			let (x2, y2) = around(gs, &mut result_value_2, &mut result_value_3, n, city);
			if gs.scenario.map.in_bounds(x2, y2) {
				add_yields(gs, city, x2, y2, true);
			}
		}
		if found {
			food_and_yields(gs, city);
		}
		found
	}

	/// The worker of the n-th tile let go of it, which leaves its area; true
	/// for none. The offsets are locals of the frame.
	pub fn stop_working_tile(gs: &mut GameState, city: CityRef, n: i32) -> bool {
		let (mut result, mut result_value) = (0, 0);
		if n == 0 {
			return true;
		}
		let mut found = false;
		let mut i = 0;
		while i <= gs.cities[city].citizens.last && !found {
			let at = i;
			i += 1;
			let Some(z) = gs.cities[city].citizens.object(at) else {
				continue;
			};
			if i32::from(gs.citizens[z].tile) != n {
				continue;
			}
			gs.citizens[z].tile = 0;
			found = true;
			let (x, y) = around(gs, &mut result, &mut result_value, n, city);
			if !gs.scenario.map.in_bounds(x, y) {
				continue;
			}
			let t = map::tile_at(gs, x, y);
			gs.tiles[t].city_area = -1;
			City::add_or_remove_tile_yield(gs, city, n, false);
		}
		if found {
			food_and_yields(gs, city);
		}
		found
	}

	/// The n-th tile put to work (`worked`) or let go, nothing for 0: it
	/// joins the city's area or leaves it, and the city's tiles' yields take
	/// its own or give them up. The first offsets go to the argument n's slot
	/// and a local, the original's wrap_y inlined; the second to `worked`'s
	/// slot and another local.
	pub fn set_tile_worked(gs: &mut GameState, city: CityRef, n: i32, worked: bool) {
		let mut result = i32::from(worked);
		let mut result_value = 0;
		let mut n_slot = n;
		if n == 0 {
			return;
		}
		let mut dy = 0;
		neighbor_offset(n, &mut n_slot, &mut dy);
		let m = &gs.scenario.map;
		let c = &gs.cities[city];
		let x = m.wrap_x(i32::from(c.x) + n_slot);
		let mut y = i32::from(c.y) + dy;
		let height = m.height;
		if m.wrap_flags & Map::wraps_y != 0 {
			if y < 0 {
				y += height;
			} else if y >= height {
				y -= height;
			}
		}
		if x < 0 || x >= m.width || y < 0 || y >= height {
			return;
		}
		let t = m.tile_at(gs, x, y);
		gs.tiles[t].city_area = if worked {
			gs.cities[city].id as i16
		} else {
			-1
		};
		let (x2, y2) = around(gs, &mut result, &mut result_value, n, city);
		let m = &gs.scenario.map;
		if x2 >= 0 && x2 < m.width && y2 >= 0 && y2 < m.height {
			add_yields(gs, city, x2, y2, worked);
		}
	}
}
