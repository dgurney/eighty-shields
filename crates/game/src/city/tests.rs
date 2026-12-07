//! Digest tests (FNV-1a of each result's four bytes) for city rules on
//! deterministic pseudo-random records: build kinds of buildings, unit types,
//! and techs, culture opinion, adding citizens and changing moods, production
//! queues, AI rush prices, and improvement bitfields.

use civ3_engine::state::EngineState;

use crate::city::city_culture::opinion;
use crate::city::{City, CityRef};
use crate::game::Game;
use crate::state::GameState;

const KINDS_DIGEST: u64 = 0x92be_b41c_62c6_f7e4;
const OPINION_DIGEST: u64 = 0x44aa_eac4_fc55_ff27;
const CITIZENS_DIGEST: u64 = 0x31c9_d485_2559_f6ce;
const QUEUE_DIGEST: u64 = 0x5ebc_d22c_2258_429d;
const PRICE_DIGEST: u64 = 0xcc69_bcb4_9667_6b62;
const BITS_DIGEST: u64 = 0x47e3_ee4b_dfe0_bc9c;
const LCG_END: u32 = 0x6c4f_08f1;

const BASIS: u64 = 0xcbf2_9ce4_8422_2325;

/// Deterministic LCG for generating test fields.
struct Lcg(u32);

impl Lcg {
	fn next(&mut self) -> u32 {
		self.0 = self.0.wrapping_mul(1_103_515_245).wrapping_add(12345);
		self.0 >> 8
	}
	fn small(&mut self) -> i32 {
		(self.next() % 3) as i32 - 1
	}
}

fn mix(h: u64, v: i32) -> u64 {
	let mut h = h;
	for b in (v as u32).to_le_bytes() {
		h ^= u64::from(b);
		h = h.wrapping_mul(0x0000_0100_0000_01b3);
	}
	h
}

fn records(gs: &mut GameState, r: &mut Lcg) {
	const B: i32 = 40;
	const U: i32 = 30;
	const T: i32 = 20;
	const R: i32 = 15;
	const G: i32 = 6;
	const C: i32 = 5;
	let s = &mut gs.scenario;
	s.resize_techs(T);
	for t in s.techs.as_mut().unwrap() {
		t.flags = r.next();
	}
	s.resize_buildings(B);
	for (b, rec) in s.buildings.as_mut().unwrap().iter_mut().enumerate() {
		let b = b as i32;
		rec.flags = r.next();
		rec.wonder_flags = r.next();
		rec.small_wonder_flags = r.next() & 0x1ff;
		rec.spaceship_part = if r.next() % 4 == 0 {
			(r.next() % 5) as i32
		} else {
			-1
		};
		rec.bombard_defence = r.small();
		rec.defence_bonus = r.small();
		rec.naval_bombard_defence = r.small();
		rec.naval_power = r.small();
		rec.air_power = r.small();
		rec.culture = r.small();
		rec.production = r.small();
		rec.happy = r.small();
		rec.happy_all_cities = r.small();
		rec.doubles_happiness_of = if r.next() % 4 == 0 {
			(r.next() % B as u32) as i32
		} else {
			-1
		};
		let mut later = || {
			if r.next() % 6 == 0 && b + 1 < B {
				b + 1 + (r.next() % (B - b - 1) as u32) as i32
			} else {
				-1
			}
		};
		rec.gain_in_every_city = later();
		rec.gain_on_continent = later();
		rec.required_tech = (r.next() % T as u32) as i32;
	}
	s.unit_types_resize(U);
	for t in s.unit_types.as_mut().unwrap() {
		t.ai_strategies = r.next();
		t.required_tech = (r.next() % T as u32) as i32;
	}
	s.resize_worker_jobs(13);
	for j in 0..13 {
		s.worker_jobs.as_mut().unwrap()[j].required_tech = (r.next() % T as u32) as i32;
		s.map.jobs[j].adds = r.next() & 0x1f;
	}
	s.resources_resize(R);
	for g in s.resources.as_mut().unwrap() {
		g.required_tech = (r.next() % T as u32) as i32;
		g.r#type = (r.next() % 3) as i32;
	}
	s.resize_governments(G);
	for g in s.governments.as_mut().unwrap() {
		g.required_tech = (r.next() % T as u32) as i32;
		g.tile_penalty = (r.next() % 2) as i32;
		g.trade_bonus = (r.next() % 2) as i32;
	}
	s.resize_citizens(C);
	for z in s.citizens.as_mut().unwrap() {
		z.required_tech = (r.next() % T as u32) as i32;
		z.luxury = (r.next() % 3) as i32;
		z.research = (r.next() % 3) as i32;
		z.tax = (r.next() % 3) as i32;
	}
}

fn citizens(gs: &mut GameState, city: CityRef, r: &mut Lcg) -> u64 {
	let mut digest = BASIS;
	for k in 0..14 {
		let mut id = -5;
		let c = &mut gs.cities[city];
		let z = c.citizens.add(&mut gs.citizens, Some(&mut id)).unwrap();
		let cid = gs.cities[city].id;
		crate::city::Citizen::init(gs, z, id, cid, if k % 3 == 0 { 5 } else { 3 });
		digest = mix(digest, id);
		digest = mix(digest, gs.citizens[z].unknown_12c);
		if r.next() % 4 == 0 {
			gs.citizens[z].status = 1;
		}
		if r.next() % 4 == 0 {
			gs.citizens[z].worker_type = (1 + r.next() % 4) as i32;
		}
		gs.citizens[z].tile = (r.next() % 5) as u8;
	}
	City::set_base_moods(gs, city);
	let moods = |gs: &GameState, digest: &mut u64| {
		let c = &gs.cities[city];
		for i in 0..=c.citizens.last {
			let mood = c.citizens.object(i).map_or(-9, |z| gs.citizens[z].mood);
			*digest = mix(*digest, mood);
		}
		for cause in c.unhappiness {
			*digest = mix(*digest, i32::from(cause));
		}
	};
	moods(gs, &mut digest);
	for k in 0..12 {
		let n = (r.next() % 5) as i32;
		let from = (r.next() % 5) as i32;
		let to = (r.next() % 5) as i32;
		if k == 4 {
			gs.cities[city].unhappiness[City::UNHAPPY_AGGRESSION as usize] = 3;
		}
		digest = mix(digest, City::change_moods(gs, city, n, from, to));
		moods(gs, &mut digest);
	}
	for race in [-1, 3, 5, 7] {
		digest = mix(digest, City::resisting_citizens(gs, city, race));
		digest = mix(digest, City::count_citizens_of_race(gs, city, race));
	}
	for mood in 0..5 {
		digest = mix(digest, City::citizens_in_mood(gs, city, mood));
	}
	for w in 0..5 {
		digest = mix(digest, City::specialists_of(gs, city, w));
	}
	digest = mix(digest, City::citizen_count(gs, city));
	digest = mix(digest, City::idle_workers(gs, city));
	for t in 0..5 {
		let z = City::worker_of_tile(gs, city, t);
		digest = mix(digest, z.map_or(-1, |z| gs.citizens[z].index));
	}
	let share = City::nationals_share(gs, city);
	digest = mix(digest, (share * 1_000_000.0) as i32);
	mix(digest, gs.game.random.state as i32)
}

#[test]
fn the_city_rules_give_the_cpp_ports_results() {
	let mut es = Box::new(EngineState::new());
	let mut gs = GameState::new(&mut es);
	let r = &mut Lcg(0x2468_ace1);
	records(&mut gs, r);

	let mut kinds = BASIS;
	for b in 0..40 {
		kinds = mix(kinds, Game::kinds_of_building(&mut gs, b, false));
		kinds = mix(kinds, Game::kinds_of_building(&mut gs, b, true));
	}
	for t in 0..30 {
		kinds = mix(kinds, Game::kinds_of_unit_type(&mut gs, t, false));
		kinds = mix(kinds, Game::kinds_of_unit_type(&mut gs, t, true));
	}
	for t in 0..20 {
		kinds = mix(kinds, Game::kinds_of_tech(&mut gs, t));
	}
	assert_eq!(kinds, KINDS_DIGEST, "the build kinds");

	gs.scenario.resize_cultures(6);
	for c in gs.scenario.cultures.as_mut().unwrap() {
		c.ratio_percent = (r.next() % 300) as i32;
	}
	let mut opinions = BASIS;
	let values = [
		0,
		1,
		5,
		20,
		99,
		100,
		101,
		150,
		199,
		200,
		300,
		1000,
		-5,
		0x7fff_ffff,
	];
	for lowest in [-1, 2] {
		gs.scenario.lowest_culture_ratio_index = lowest;
		for mine in values {
			for theirs in values {
				let unused = gs.unknown_00a2a7e8;
				opinions = mix(opinions, opinion(&mut gs, unused, mine, theirs));
			}
		}
	}
	assert_eq!(opinions, OPINION_DIGEST, "the culture opinion");

	gs.scenario.resize_difficulties(4);
	for d in gs.scenario.difficulties.as_mut().unwrap() {
		d.content_citizens = (r.next() % 6) as i32;
	}
	gs.scenario.default_citizen = 0;
	gs.players[1].id = 1;
	gs.players[1].race = 3;
	gs.players[1].difficulty = 2;
	gs.game.turn = 57;
	gs.game.random.state = 0x0123_4567;
	// The fields the steps read are those the original's constructor leaves
	// zero, but for the citizens' empty list, which the default city lacks.
	let city = gs.cities.insert(City::default());
	gs.cities[city].citizens = crate::id_list::CitizensList::new();
	gs.cities[city].id = 7;
	gs.cities[city].owner = 1;
	assert_eq!(citizens(&mut gs, city, r), CITIZENS_DIGEST, "the citizens");

	let mut queue = BASIS;
	for _ in 0..60 {
		let op = r.next() % 3;
		let r#type = (1 + r.next() % 2) as i32;
		let id = (r.next() % 6) as i32;
		let index = (r.next() % 11) as i32 - 1;
		let c = &mut gs.cities[city];
		if op == 0 {
			let insert = r.next() % 2 == 0;
			queue = mix(queue, i32::from(c.queue_add(r#type, id, index, insert)));
		} else if op == 1 && (0..9).contains(&index) {
			c.queue_set(r#type, id, index, (r.next() % 2) as i32);
		} else {
			queue = mix(queue, i32::from(c.queue_has(r#type, id)));
		}
		queue = mix(queue, c.queue_count);
		for q in c.queue {
			queue = mix(queue, q.r#type);
			queue = mix(queue, q.id);
		}
	}
	assert_eq!(queue, QUEUE_DIGEST, "the production queue");

	let mut price = BASIS;
	for human in [0, 2] {
		gs.game.human_players = human;
		for difficulty in 0..6 {
			gs.game.difficulty = difficulty;
			for n in [-3, 0, 1, 2, 3, 7, 24, 100] {
				for kind in 0..3 {
					for reason in 0..9 {
						price = mix(price, City::hurry_price(&mut gs, city, n, kind, reason));
					}
				}
			}
		}
	}
	assert_eq!(price, PRICE_DIGEST, "the AI's price of a rush");

	let mut bits = BASIS;
	let b = &mut gs.cities[city].improvements;
	b.init(200, true);
	for _ in 0..300 {
		let i = (r.next() % 256) as i32;
		let on = r.next() % 3 != 0;
		b.set(i, on);
		bits = mix(bits, i32::from(b.contains((r.next() % 256) as i32)));
	}
	b.init(77, false);
	for byte in b.bits {
		bits = mix(bits, i32::from(byte));
	}
	bits = mix(bits, b.bit_count);
	bits = mix(bits, b.byte_count);
	b.init(-9, false);
	bits = mix(bits, b.byte_count);
	assert_eq!(bits, BITS_DIGEST, "the improvements' bits");
	assert_eq!(r.0, LCG_END, "the generator's draws");
}

/// A building past the 256 bits is none, and none is set for it.
#[test]
fn an_improvement_past_256_is_none() {
	let mut b = crate::city::Bitmap::default();
	b.init(300, true);
	b.set(256, true);
	b.set(299, true);
	b.set(-1, true);
	assert!(!b.contains(256) && !b.contains(299) && !b.contains(-1));
	assert_eq!(b.bits, [0; 32]);
	assert_eq!((b.bit_count, b.byte_count), (300, 38));
}
