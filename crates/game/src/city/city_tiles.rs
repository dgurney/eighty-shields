//! A city's citizens at work, the tiles of its area they work, its
//! specialists, the food they eat, and a new citizen in its list.
//!
//! The original inlines the food its citizens eat in each of these.

use civ3_base::Arena;

use crate::city::{Citizen, CitizenRef, City, CityRef};
use crate::map::map::neighbor_offset;
use crate::player::Leader;
use crate::state::{GameState, map, scenario};
use crate::trash_array::{CitizensList, TrashSlot};

// The yields a tile gives (food, shields and commerce), and the slots a
// citizens' list starts with.
const YIELD_KINDS: i32 = 3;
const FIRST_CAPACITY: i32 = 100;

fn default_citizen(gs: &GameState) -> i32 {
	gs.scenario.default_citizen
}

/// The n-th tile around the city, by neighbor_offset, wrapped by the map's
/// wrap_x and wrap_y.
fn around(gs: &GameState, n: i32, city: CityRef) -> (i32, i32) {
	let (dx, dy) = neighbor_offset(n);
	let map = &gs.scenario.map;
	let city_data = &gs.cities[city];
	(
		map.wrap_x(i32::from(city_data.x) + dx),
		map.wrap_y(i32::from(city_data.y) + dy),
	)
}

/// Its tiles' yields with those of (x, y) added or taken.
fn add_yields(gs: &mut GameState, city: CityRef, x: i32, y: i32, add: bool) {
	for k in 0..YIELD_KINDS {
		let v = City::square_yield(gs, city, k, x, y);
		let had = gs.cities[city].tile_yields[k as usize];
		gs.cities[city].tile_yields[k as usize] = if add { had + v } else { had - v };
	}
}

/// A specialist made a worker of the scenario's default citizen, its tile
/// none, and the city's count of specialists one less, at least 0.
fn unspecialize(gs: &mut GameState, city: CityRef, citizen: CitizenRef) {
	let worker = default_citizen(gs);
	let c = &mut gs.citizens[citizen];
	c.worker_type = worker;
	c.tile = 0;
	let p = &mut gs.cities[city].population;
	p.specialists = (p.specialists - 1).max(0);
}

/// In disorder its people eat what its tiles yield; else the food per
/// citizen of those that do not resist, which the original counts inline.
pub(crate) fn eat(gs: &mut GameState, city: CityRef) {
	let per = gs.scenario.rules.food_per_citizen;
	let city_data = &gs.cities[city];
	let eaten = if city_data.status & City::CIVIL_DISORDER != 0 {
		city_data.tile_yields[0]
	} else {
		let eating = city_data.population.size - City::num_resisters(gs, city, -1);
		(eating as u32).wrapping_mul(per as u32) as i32
	};
	let city_data = &mut gs.cities[city];
	city_data.yields[City::FOOD_EATEN as usize] = eaten;
	city_data.yields[City::FOOD_SURPLUS as usize] =
		city_data.tile_yields[0] - city_data.yields[City::FOOD_EATEN as usize];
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

/// Its workers, in slot order.
fn workers(gs: &GameState, city: CityRef) -> impl Iterator<Item = CitizenRef> + '_ {
	(0..=gs.cities[city].citizens.last).filter_map(move |i| worker(gs, city, i))
}

impl CitizensList {
	/// The list made with 100 free slots where it has none, its slots
	/// doubled where all are taken, and a new citizen, constructed as the
	/// CITY record's read constructs one, put in its first free slot or after
	/// its last: the citizen and its slot.
	pub fn add(&mut self, citizens: &mut Arena<Citizen>) -> (CitizenRef, i32) {
		let list = &mut self.0;
		if list.slots.is_none() {
			list.capacity = FIRST_CAPACITY;
			list.slots = Some(vec![TrashSlot::EMPTY; FIRST_CAPACITY as usize]);
			list.free_head = -1;
			list.free_count = 0;
			list.last = -1;
		}
		if list.last == list.capacity - 1 && list.free_count == 0 {
			list.grow();
		}
		let at = if list.free_count > 0 {
			let at = list.free_head;
			list.free_count -= 1;
			list.free_head =
				list.slots.as_ref().expect("the list's slots, made above")[at as usize].next_free;
			at
		} else {
			list.last += 1;
			list.last
		};
		let z = citizens.insert(Citizen::default());
		citizens[z] = Citizen::new(z);
		let slot = &mut list.slots.as_mut().expect("the list's slots, made above")[at as usize];
		slot.item = Some(z);
		slot.next_free = -1;
		(z, at)
	}
}

impl Citizen {
	/// The head variant is rolled once at creation and saved with the citizen.
	pub fn init(gs: &mut GameState, citizen: CitizenRef, index: i32, city_id: i32, race: i32) {
		let turn = gs.game.turn;
		let draw = gs.game.random.draw(2) & 0xFFFF;
		let worker = default_citizen(gs);
		let z = &mut gs.citizens[citizen];
		z.race_turn = turn;
		z.index = index;
		z.city_id = city_id;
		z.race = race;
		z.head_variant = draw;
		z.worker_type = worker;
		z.status = 0;
		z.tile = 0;
		z.mood = Citizen::CONTENT;
		z.owner_race = -1;
		z.owner_turn = -1;
	}
}

impl City {
	/// Its tiles' yields with those of the n-th tile around it added or
	/// taken.
	pub fn working_tile_yield(gs: &mut GameState, city: CityRef, n: i32, add: bool) {
		let (x, y) = around(gs, n, city);
		if gs.scenario.map.in_bounds(x, y) {
			add_yields(gs, city, x, y, add);
		}
	}

	/// The food its citizens eat and the food over.
	pub fn update_food_consumption(gs: &mut GameState, city: CityRef) {
		eat(gs, city);
	}

	/// That and its production, commerce and happiness anew.
	pub fn base_compute(gs: &mut GameState, city: CityRef) {
		food_and_yields(gs, city);
	}

	/// Up to `count` specialists made workers again: the citizen of `first`
	/// first, where `count` is above 0, then the others from the list's end,
	/// while its count of specialists is not below 0; how many.
	pub fn decrement_specialists(gs: &mut GameState, city: CityRef, count: i32, first: i32) -> i32 {
		let mut reset = 0;
		if count > 0
			&& first != -1
			&& let Some(z) = gs.cities[city].citizens.object(first)
			&& Citizen::is_specialist(gs, z)
		{
			unspecialize(gs, city, z);
			reset = 1;
		}
		for i in (0..=gs.cities[city].citizens.last).rev() {
			if reset >= count || gs.cities[city].population.specialists < 0 {
				break;
			}
			if let Some(z) = gs.cities[city].citizens.object(i)
				&& Citizen::is_specialist(gs, z)
			{
				unspecialize(gs, city, z);
				reset += 1;
			}
		}
		if reset > 0 {
			food_and_yields(gs, city);
		}
		reset
	}

	/// A worker that does not resist made a specialist of a kind (the best
	/// for -1) other than the default citizen, its tile let go of.
	pub fn promote_to_specialist(
		gs: &mut GameState,
		city: CityRef,
		citizen: Option<CitizenRef>,
		mut kind: i32,
	) -> bool {
		let Some(z) = citizen else {
			return false;
		};
		if gs.citizens[z].status != 0 || Citizen::is_specialist(gs, z) {
			return false;
		}
		if kind == -1 {
			kind = City::best_specialist_for(gs, city, 0);
		}
		if kind == default_citizen(gs) {
			return false;
		}
		gs.citizens[z].worker_type = kind;
		gs.citizens[z].mood = Citizen::SPECIALIST;
		let worked = i32::from(gs.citizens[z].tile);
		if worked != 0 {
			let (x, y) = around(gs, worked, city);
			if gs.scenario.map.in_bounds(x, y) {
				let t = map::tile_at(gs, x, y);
				gs.tiles[t].city_area = -1;
				City::working_tile_yield(gs, city, worked, false);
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
	pub fn best_specialist_for(gs: &GameState, city: CityRef, k: i32) -> i32 {
		let yield_of = |gs: &GameState, kind: i32| {
			let citizen = scenario::record(gs.scenario.citizens.as_deref(), kind);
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
		for kind in 0..gs.scenario.citizen_count {
			if kind != first {
				let tech = scenario::record(gs.scenario.citizens.as_deref(), kind).required_tech;
				if Leader::has_tech(gs, owner, tech) && yield_of(gs, kind) > most {
					most = yield_of(gs, kind);
					best = kind;
				}
			}
		}
		best
	}

	/// Whether a worker can be made a specialist: one that does not resist
	/// and is no specialist; with `any`, that is enough; else one that also
	/// works no tile, or the food of the tile the city gives up first (its
	/// slot ai_worst_working_tile) no more than its surplus, at least 0.
	pub fn can_make_specialists(gs: &mut GameState, city: CityRef, any: bool) -> bool {
		if workers(gs, city).next().is_none() {
			return false;
		}
		if any || workers(gs, city).any(|z| gs.citizens[z].tile == 0) {
			return true;
		}
		let worst = City::ai_worst_working_tile(gs, city);
		if worst == 0 {
			return false;
		}
		let (x, y) = around(gs, worst, city);
		let surplus = gs.cities[city].yields[City::FOOD_SURPLUS as usize];
		City::square_yield(gs, city, 0, x, y) <= surplus.max(0)
	}

	/// Up to `count` workers that do not resist made specialists of `kind`
	/// (the best for -1, the first time; none for the default citizen): first
	/// those that work no tile; else, without `any`, those that work the tile
	/// the city gives up first (its slot ai_worst_working_tile, asked anew for
	/// each), whose tile is let go of. The food and yields anew if any was.
	/// Returns those made.
	pub fn increment_specialists(
		gs: &mut GameState,
		city: CityRef,
		count: i32,
		any: bool,
		kind: i32,
	) -> i32 {
		Self::make_specialists(gs, city, count, any, kind, |gs| {
			Self::ai_worst_working_tile(gs, city)
		})
	}

	/// The governor can reuse tile yields across successive entertainers.
	pub(crate) fn make_specialists(
		gs: &mut GameState,
		city: CityRef,
		count: i32,
		any: bool,
		mut kind: i32,
		mut worst_worked: impl FnMut(&mut GameState) -> i32,
	) -> i32 {
		let mut made = 0;
		if count <= 0 {
			return 0;
		}
		loop {
			let idle = workers(gs, city).find(|&w| gs.citizens[w].tile == 0);
			let z = match idle {
				Some(z) => z,
				None if any => break,
				None => {
					let worst = worst_worked(gs);
					let Some(z) =
						workers(gs, city).find(|&w| i32::from(gs.citizens[w].tile) == worst)
					else {
						break;
					};
					z
				}
			};
			if kind == -1 {
				kind = City::best_specialist_for(gs, city, 0);
			}
			if kind == default_citizen(gs) {
				break;
			}
			gs.citizens[z].worker_type = kind;
			gs.citizens[z].mood = Citizen::SPECIALIST;
			let worked = i32::from(gs.citizens[z].tile);
			if worked != 0 {
				let (x, y) = around(gs, worked, city);
				if gs.scenario.map.in_bounds(x, y) {
					let t = map::tile_at(gs, x, y);
					gs.tiles[t].city_area = -1;
					City::working_tile_yield(gs, city, worked, false);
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
		while City::can_make_specialists(gs, city, false) {
			let happy = City::citizens_in_mood(gs, city, Citizen::HAPPY);
			if City::citizens_in_mood(gs, city, Citizen::UNHAPPY) <= happy {
				return;
			}
			let best = City::best_specialist_for(gs, city, 0);
			if City::increment_specialists(gs, city, 1, false, best) == 0 {
				return;
			}
		}
	}

	/// The first worker that works no tile, resists not and is no
	/// specialist put to work the n-th tile (none for 0), which joins its
	/// area.
	pub fn add_working_tile(gs: &mut GameState, city: CityRef, n: i32) -> bool {
		if !City::assign_worker(gs, city, n) {
			return false;
		}
		food_and_yields(gs, city);
		true
	}

	/// Change the assignment and tile totals. A governor assigning a
	/// whole city needs only its food balance between choices.
	pub(crate) fn assign_worker(gs: &mut GameState, city: CityRef, n: i32) -> bool {
		let zs = &gs.cities[city].citizens;
		let Some(z) = (0..=zs.last).filter_map(|i| zs.object(i)).find(|&z| {
			gs.citizens[z].status == 0 && !Citizen::is_specialist(gs, z) && gs.citizens[z].tile == 0
		}) else {
			return false;
		};
		gs.citizens[z].tile = n as u8;
		if n != 0 {
			let (x, y) = around(gs, n, city);
			if gs.scenario.map.in_bounds(x, y) {
				let t = map::tile_at(gs, x, y);
				gs.tiles[t].city_area = gs.cities[city].id as i16;
				add_yields(gs, city, x, y, true);
			}
		}
		true
	}

	/// The worker of the n-th tile let go of it, which leaves its area; true
	/// for none.
	pub fn remove_working_tile(gs: &mut GameState, city: CityRef, n: i32) -> bool {
		if n == 0 {
			return true;
		}
		if !City::release_worker(gs, city, n) {
			return false;
		}
		food_and_yields(gs, city);
		true
	}

	pub(crate) fn release_worker(gs: &mut GameState, city: CityRef, n: i32) -> bool {
		let zs = &gs.cities[city].citizens;
		let Some(z) = (0..=zs.last)
			.filter_map(|i| zs.object(i))
			.find(|&z| i32::from(gs.citizens[z].tile) == n)
		else {
			return false;
		};
		gs.citizens[z].tile = 0;
		let (x, y) = around(gs, n, city);
		if gs.scenario.map.in_bounds(x, y) {
			let t = map::tile_at(gs, x, y);
			gs.tiles[t].city_area = -1;
			City::working_tile_yield(gs, city, n, false);
		}
		true
	}

	/// The n-th tile put to work (`worked`) or let go, nothing for 0: it
	/// joins the city's area or leaves it, and the city's tiles' yields take
	/// its own or give them up.
	pub fn set_tile_worked(gs: &mut GameState, city: CityRef, n: i32, worked: bool) {
		if n == 0 {
			return;
		}
		let (x, y) = around(gs, n, city);
		if !gs.scenario.map.in_bounds(x, y) {
			return;
		}
		let t = map::tile_at(gs, x, y);
		gs.tiles[t].city_area = if worked {
			gs.cities[city].id as i16
		} else {
			-1
		};
		add_yields(gs, city, x, y, worked);
	}
}
