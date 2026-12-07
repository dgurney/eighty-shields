//! Buildings, unit types and techs mapped to the 15 governor
//! production-category bits.

use crate::biq::building::Building;
use crate::game::Game;
use crate::state::{GameState, scenario};

/// A flag of a record and the kinds it gives, and those it gives more where
/// it counts often.
struct Kinds {
	flag: u32,
	kinds: i32,
	often: i32,
}

const fn k(flag: u32, kinds: i32) -> Kinds {
	Kinds {
		flag,
		kinds,
		often: 0,
	}
}

const fn ko(flag: u32, kinds: i32, often: i32) -> Kinds {
	Kinds { flag, kinds, often }
}

fn of(flags: u32, often: bool, table: &[Kinds]) -> i32 {
	let mut k = 0;
	for e in table {
		if flags & e.flag != 0 {
			k |= e.kinds | if often { e.often } else { 0 };
		}
	}
	k
}

const BUILDING_FLAGS: [Kinds; 21] = [
	k(0x2, 0x3),
	k(0x4, 0x400),
	k(0x8, 0x200),
	k(0x10, 0x800),
	k(0x20, 0x80),
	k(0x40, 0xd80),
	k(0x80, 0x2),
	k(0x100, 0xd00),
	ko(0x200, 0x80, 0x18),
	k(0x400, 0x1200),
	k(0x800, 0x80),
	k(0x1000, 0x80),
	k(0x20000, 0x20),
	k(0x40000, 0x40),
	k(0x80000, 0x800),
	k(0x100000, 0x1000),
	k(0x200000, 0x1000),
	k(0x400000, 0x200),
	k(0x800000, 0x100),
	k(0x1000000, 0x80),
	k(0x2000000, 0xe00),
];
const WONDER_FLAGS: [Kinds; 15] = [
	k(0x1, 0x3020),
	k(0x2, 0x400),
	k(0x4, 0x3),
	k(0x8, 0x2020),
	k(0x4000, 0x2020),
	k(0x10, 0x400),
	k(0x20, 0xc00),
	k(0x40, 0x67),
	k(0x80, 0x1800),
	k(0x100, 0x4),
	ko(0x200, 0x80, 0x18),
	k(0x400, 0x400),
	k(0x800, 0x200),
	k(0x1000, 0x2),
	ko(0x2000, 0, 0x1000),
];
const SMALL_WONDER_FLAGS: [Kinds; 9] = [
	k(0x1, 0x1),
	k(0x2, 0x1),
	k(0x4, 0x1),
	k(0x8, 0x800),
	k(0x10, 0x2000),
	k(0x20, 0xd00),
	k(0x40, 0x2),
	ko(0x80, 0, 0x3),
	k(0x100, 0x23),
];
const UNIT_STRATEGIES: [Kinds; 17] = [
	ko(0x1, 0x1, 0x2000),
	ko(0x2, 0x2, 0x2000),
	k(0x4, 0x4),
	k(0x8, 0x2000),
	k(0x10, 0x1),
	k(0x20, 0x4),
	k(0x40, 0x40),
	k(0x80, 0x40),
	ko(0x100, 0x20, 0x2000),
	k(0x200, 0x40),
	ko(0x400, 0x20, 0x2000),
	ko(0x800, 0x20, 0x40),
	ko(0x1000, 0x10, 0x1d80),
	ko(0x2000, 0x8, 0x80),
	k(0x8000, 0x4),
	k(0x10000, 0x4),
	ko(0x20000, 0x20, 0x4),
];
const TECH_FLAGS: [Kinds; 18] = [
	k(0x1, 0x3),
	k(0x2, 0x80),
	k(0x4, 0x2),
	k(0x8, 0x80),
	k(0x10, 0x2),
	k(0x20, 0x101),
	k(0x40, 0x100),
	k(0x80, 0x40),
	k(0x100, 0x2),
	k(0x200, 0x2001),
	k(0x400, 0x1),
	k(0x800, 0x1000),
	k(0x1000, 0x800),
	k(0x2000, 0x1000),
	k(0x4000, 0x1000),
	k(0x8000, 0x2000),
	k(0x10000, 0x1000),
	k(0x40000, 0x1d90),
];
const JOB_ADDS: [Kinds; 5] = [
	k(0x4, 0x100),
	k(0x8, 0x80),
	k(0x10, 0x2),
	k(0x1, 0x1e02),
	k(0x2, 0x182),
];

const MAP_JOBS: u32 = 13;

fn happy(b: &Building) -> bool {
	b.happy > 0 || b.happy_all_cities > 0
}

impl Game {
	/// The kinds of builds that a BLDG record is, those its often counts for
	/// with `often`; recursively including kinds from buildings gained free
	/// in every city or on the continent.
	pub fn kinds_of_building(gs: &mut GameState, building: i32, often: bool) -> i32 {
		let b = scenario::building(gs, building);
		let (every, continent) = (b.gain_in_every_city, b.gain_on_continent);
		let mut k = 0;
		if every != -1 {
			k = Game::kinds_of_building(gs, every, often);
		}
		if continent != -1 {
			k |= Game::kinds_of_building(gs, continent, often);
		}
		let b = scenario::building(gs, building);
		k |= of(b.flags, often, &BUILDING_FLAGS);
		k |= of(b.wonder_flags, often, &WONDER_FLAGS);
		k |= of(b.small_wonder_flags, often, &SMALL_WONDER_FLAGS);
		if b.spaceship_part != -1 && often {
			k |= 0x2480;
		}
		if b.bombard_defence > 0 || b.defence_bonus > 0 {
			k |= 0x2;
		}
		if b.naval_bombard_defence > 0 || b.naval_power > 0 {
			k |= 0x22;
		}
		if b.air_power > 0 {
			k |= 0x42;
		}
		if b.culture > 0 {
			k |= 0x4000;
		}
		if b.production > 0 {
			k |= 0x100;
		}
		if happy(b) {
			k |= 0x200;
		}
		if b.doubles_happiness_of != -1 && happy(scenario::building(gs, b.doubles_happiness_of)) {
			k |= 0x200;
		}
		k
	}

	/// The kinds of builds that a PRTO record is, by its AI strategies.
	pub fn kinds_of_unit_type(gs: &mut GameState, r#type: i32, often: bool) -> i32 {
		of(
			scenario::unit_type(gs, r#type).ai_strategies,
			often,
			&UNIT_STRATEGIES,
		)
	}

	/// The kinds of builds that a TECH record allows: by its flags, the
	/// map's worker jobs, resources, unit types, governments, buildings and
	/// specialists that need it.
	///
	/// A worker job past the scenario's TFRM records, of an edited scenario
	/// with fewer than the map's 13, needs no tech, where the original
	/// reads its tech past the records.
	pub fn kinds_of_tech(gs: &mut GameState, tech: i32) -> i32 {
		let s = &gs.scenario;
		let mut k = of(scenario::tech(gs, tech).flags, false, &TECH_FLAGS);
		let m = &s.map;
		let jobs = s.worker_jobs.as_deref().unwrap_or(&[]);
		for j in 0..MAP_JOBS {
			if jobs
				.get(j as usize)
				.is_some_and(|job| job.required_tech == tech)
			{
				k |= of(m.jobs[j as usize].adds, false, &JOB_ADDS);
			}
		}
		for i in 0..s.resource_count {
			let r = scenario::resource(gs, i);
			if r.required_tech != tech {
				continue;
			}
			if r.is_tradable() {
				k |= 0x1000;
			}
			if r.is_strategic() {
				k |= 0x100;
			}
			if r.is_luxury() {
				k |= 0x200;
			}
		}
		let types = gs.scenario.unit_type_count;
		for i in 0..types {
			if scenario::unit_type(gs, i).required_tech == tech {
				k |= Game::kinds_of_unit_type(gs, i, true);
			}
		}
		let governments = gs.scenario.government_count;
		for i in 0..governments {
			let gov = scenario::government(gs, i);
			if gov.required_tech != tech {
				continue;
			}
			if gov.tile_penalty == 0 {
				k |= 0xf80;
			}
			if gov.trade_bonus != 0 {
				k |= 0xe00;
			}
		}
		let buildings = gs.scenario.building_count;
		for i in 0..buildings {
			if scenario::building(gs, i).required_tech == tech {
				k |= Game::kinds_of_building(gs, i, true);
			}
		}
		let citizens = gs.scenario.citizen_count;
		for i in 0..citizens {
			let z = scenario::record(&gs.scenario.citizens, i);
			if z.required_tech != tech {
				continue;
			}
			if z.luxury != 0 {
				k |= 0x200;
			}
			if z.research != 0 {
				k |= 0x400;
			}
			if z.tax != 0 {
				k |= 0x800;
			}
		}
		k
	}
}
