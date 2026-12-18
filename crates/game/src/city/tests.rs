//! Behavior tests for city build categories, culture opinions, citizens,
//! production queues, AI rush prices, and improvement bitfields.

use std::fmt::Write as _;

use civ3_engine::state::EngineState;

use crate::city::city_culture::opinion;
use crate::city::{Bitmap, Citizen, City, CityRef, cities};
use crate::game::Game;
use crate::state::GameState;
use crate::testing::Lcg;
use crate::trash_array::CitizensList;

fn records(gs: &mut GameState, rng: &mut Lcg) {
	const B: i32 = 40;
	const U: i32 = 30;
	const T: i32 = 20;
	const R: i32 = 15;
	const G: i32 = 6;
	const C: i32 = 5;
	let scenario = &mut gs.scenario;
	scenario.resize_techs(T);
	for t in scenario.techs.as_mut().unwrap() {
		t.flags = rng.next();
	}
	scenario.resize_buildings(B);
	for (b, rec) in scenario.buildings.as_mut().unwrap().iter_mut().enumerate() {
		let b = b as i32;
		rec.flags = rng.next();
		rec.wonder_flags = rng.next();
		rec.small_wonder_flags = rng.next() & 0x1ff;
		rec.spaceship_part = if rng.next().is_multiple_of(4) {
			(rng.next() % 5) as i32
		} else {
			-1
		};
		rec.bombard_defence = rng.below(3) - 1;
		rec.defence_bonus = rng.below(3) - 1;
		rec.naval_bombard_defence = rng.below(3) - 1;
		rec.naval_power = rng.below(3) - 1;
		rec.air_power = rng.below(3) - 1;
		rec.culture = rng.below(3) - 1;
		rec.production = rng.below(3) - 1;
		rec.happy = rng.below(3) - 1;
		rec.happy_all_cities = rng.below(3) - 1;
		rec.doubles_happiness_of = if rng.next().is_multiple_of(4) {
			(rng.next() % B as u32) as i32
		} else {
			-1
		};
		let mut later = || {
			if rng.next().is_multiple_of(6) && b + 1 < B {
				b + 1 + (rng.next() % (B - b - 1) as u32) as i32
			} else {
				-1
			}
		};
		rec.gain_in_every_city = later();
		rec.gain_on_continent = later();
		rec.required_tech = (rng.next() % T as u32) as i32;
	}
	scenario.unit_types_resize(U);
	for t in scenario.unit_types.as_mut().unwrap() {
		t.ai_strategies = rng.next();
		t.required_tech = (rng.next() % T as u32) as i32;
	}
	scenario.resize_worker_jobs(13);
	for j in 0..13 {
		scenario.worker_jobs.as_mut().unwrap()[j].required_tech = (rng.next() % T as u32) as i32;
		scenario.map.jobs[j].adds = rng.next() & 0x1f;
	}
	scenario.resources_resize(R);
	for g in scenario.resources.as_mut().unwrap() {
		g.required_tech = (rng.next() % T as u32) as i32;
		g.r#type = (rng.next() % 3) as i32;
	}
	scenario.resize_governments(G);
	for g in scenario.governments.as_mut().unwrap() {
		g.required_tech = (rng.next() % T as u32) as i32;
		g.tile_penalty = (rng.next() % 2) as i32;
		g.trade_bonus = (rng.next() % 2) as i32;
	}
	scenario.resize_citizens(C);
	for z in scenario.citizens.as_mut().unwrap() {
		z.required_tech = (rng.next() % T as u32) as i32;
		z.luxury = (rng.next() % 3) as i32;
		z.research = (rng.next() % 3) as i32;
		z.tax = (rng.next() % 3) as i32;
	}
}

#[test]
fn build_kinds_match_expected() {
	let mut es = Box::new(EngineState::new());
	let mut gs = GameState::new(&mut es);
	let rng = &mut Lcg::new(0x2468_ace1);
	records(&mut gs, rng);

	let mut actual = String::from("normal/often are governor production-category bit masks.\n");
	for b in 0..40 {
		let normal = Game::building_governor_flags(&gs, b, false);
		let often = Game::building_governor_flags(&gs, b, true);
		writeln!(
			actual,
			"building {b:02}: normal={normal:#06x} often={often:#06x}"
		)
		.unwrap();
	}
	for t in 0..30 {
		let normal = Game::unit_governor_flags(&gs, t, false);
		let often = Game::unit_governor_flags(&gs, t, true);
		writeln!(
			actual,
			"unit_type {t:02}: normal={normal:#06x} often={often:#06x}"
		)
		.unwrap();
	}
	for t in 0..20 {
		let kinds = Game::tech_governor_flags(&gs, t);
		writeln!(actual, "tech {t:02}: kinds={kinds:#06x}").unwrap();
	}
	assert_eq!(rng.draws, 886, "scenario record draws");
	crate::testing::assert_expected(
		"build_kinds.txt",
		&actual,
		include_str!("expected/build_kinds.txt"),
	);
}

#[test]
fn culture_opinions_match_expected() {
	let mut es = Box::new(EngineState::new());
	let mut gs = GameState::new(&mut es);
	let mut r = Lcg::new(0x678d_5af3);
	let generated = std::array::from_fn(|_| (r.next() % 300) as i32);
	let mut actual = String::new();
	for ratios in [[100, 0, 200, 50, 300, 150], generated] {
		gs.scenario.resize_cultures(ratios.len() as i32);
		for (c, ratio) in gs
			.scenario
			.cultures
			.as_mut()
			.unwrap()
			.iter_mut()
			.zip(ratios)
		{
			c.ratio_percent = ratio;
		}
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

		writeln!(actual, "culture ratio_percent by record index: {ratios:?}").unwrap();
		writeln!(actual, "mine/theirs values: {values:?}").unwrap();
		for lowest in [-1, 2] {
			gs.scenario.lowest_culture_ratio_index = lowest;
			for mine in values {
				for theirs in values {
					let result = opinion(&gs, mine, theirs);
					writeln!(
						actual,
						"lowest={lowest} mine={mine} theirs={theirs}: opinion={result}"
					)
					.unwrap();
				}
			}
		}
	}
	crate::testing::assert_expected(
		"culture_opinions.txt",
		&actual,
		include_str!("expected/culture_opinions.txt"),
	);
}

fn insert_city(gs: &mut GameState) -> CityRef {
	gs.players[1].id = 1;
	gs.players[1].race = 3;
	gs.players[1].difficulty = 2;
	// The default city lacks the empty citizen list left by the original's
	// constructor; the other fields these tests read are already zero.
	let city = gs.cities.insert(City::default());
	gs.cities[city].citizens = CitizensList::new();
	gs.cities[city].id = 7;
	gs.cities[city].owner = 1;
	city
}

fn mood_name(mood: i32) -> &'static str {
	match mood {
		Citizen::HAPPY => "happy",
		Citizen::CONTENT => "content",
		Citizen::UNHAPPY => "unhappy",
		Citizen::RESISTING => "resisting",
		Citizen::SPECIALIST => "specialist",
		_ => "unknown",
	}
}

fn mood_state(gs: &GameState, city: CityRef) -> String {
	let city_data = &gs.cities[city];
	let moods: Vec<i32> = (0..=city_data.citizens.last)
		.map(|i| {
			city_data
				.citizens
				.object(i)
				.map_or(-9, |z| gs.citizens[z].mood)
		})
		.collect();
	format!("moods={moods:?} unhappiness={:?}", city_data.unhappiness)
}

#[test]
fn citizen_moods_and_queries_match_expected() {
	let mut actual = String::new();
	for generated in [false, true] {
		writeln!(actual, "generated_changes={generated}").unwrap();
		citizen_moods(&mut actual, generated);
	}
	crate::testing::assert_expected(
		"citizens.txt",
		&actual,
		include_str!("expected/citizens.txt"),
	);
}

fn citizen_moods(actual: &mut String, generated: bool) {
	let mut es = Box::new(EngineState::new());
	let mut gs = GameState::new(&mut es);
	let mut rng = Lcg::new(0x2468_ace1);
	if generated {
		records(&mut gs, &mut rng);
		gs.scenario.resize_cultures(6);
		for c in gs.scenario.cultures.as_mut().unwrap() {
			c.ratio_percent = (rng.next() % 300) as i32;
		}
	} else {
		gs.scenario.resize_citizens(5);
	}
	gs.scenario.resize_difficulties(4);
	for (d, content) in gs
		.scenario
		.difficulties
		.as_mut()
		.unwrap()
		.iter_mut()
		.zip([2, 4, 3, 5])
	{
		d.content_citizens = if generated {
			(rng.next() % 6) as i32
		} else {
			content
		};
	}
	gs.scenario.default_citizen = 0;
	gs.game.turn = 57;
	gs.game.random.state = 0x0123_4567;
	let city = insert_city(&mut gs);

	actual.push_str("mood indexes: 0=happy 1=content 2=unhappy 3=resisting 4=specialist\n");
	for k in 0..14 {
		let (z, id) = gs.cities[city].citizens.add(&mut gs.citizens);
		let cid = gs.cities[city].id;
		let race = if k % 3 == 0 { 5 } else { 3 };
		Citizen::init(&mut gs, z, id, cid, race);
		if rng.next().is_multiple_of(4) {
			gs.citizens[z].status = 1;
		}
		if rng.next().is_multiple_of(4) {
			gs.citizens[z].worker_type = (1 + rng.next() % 4) as i32;
		}
		gs.citizens[z].tile = (rng.next() % 5) as u8;
		let citizen = &gs.citizens[z];
		writeln!(
			actual,
			"citizen {id:02}: draw={} race={} status={} worker_type={} tile={}",
			citizen.head_variant, citizen.race, citizen.status, citizen.worker_type, citizen.tile,
		)
		.unwrap();
	}

	City::set_base_moods(&mut gs, city);
	writeln!(actual, "base: {}", mood_state(&gs, city)).unwrap();
	let changes = if generated {
		std::array::from_fn(|_| {
			(
				(rng.next() % 5) as i32,
				(rng.next() % 5) as i32,
				(rng.next() % 5) as i32,
			)
		})
	} else {
		[
			(2, Citizen::CONTENT, Citizen::HAPPY),
			(1, Citizen::HAPPY, Citizen::UNHAPPY),
			(2, Citizen::UNHAPPY, Citizen::CONTENT),
			(2, Citizen::UNHAPPY, Citizen::CONTENT),
			(1, Citizen::CONTENT, Citizen::UNHAPPY),
			(20, Citizen::CONTENT, Citizen::HAPPY),
			(20, Citizen::HAPPY, Citizen::UNHAPPY),
			(2, Citizen::RESISTING, Citizen::HAPPY),
			(2, Citizen::CONTENT, Citizen::RESISTING),
			(2, Citizen::SPECIALIST, Citizen::HAPPY),
			(2, Citizen::CONTENT, Citizen::SPECIALIST),
			(0, Citizen::CONTENT, Citizen::HAPPY),
		]
	};
	let aggression_step = if generated { 4 } else { 3 };
	for (k, (n, from, to)) in changes.into_iter().enumerate() {
		if k == aggression_step {
			gs.cities[city].unhappiness[City::UNHAPPY_AGGRESSION as usize] = 3;
		}
		let changed = City::alter_citizen_moods(&mut gs, city, n, from, to);
		writeln!(
			actual,
			"change {k:02}: n={n} from={}({from}) to={}({to}) changed={changed} {}",
			mood_name(from),
			mood_name(to),
			mood_state(&gs, city),
		)
		.unwrap();
	}

	for race in [-1, 3, 5, 7] {
		let resisting = City::num_resisters(&gs, city, race);
		let count = City::count_citizens_of_race(&gs, city, race);
		writeln!(
			actual,
			"race {race}: resisting={resisting} citizens={count}"
		)
		.unwrap();
	}
	for mood in 0..5 {
		let count = City::citizens_in_mood(&gs, city, mood);
		writeln!(actual, "mood {mood}: citizens={count}").unwrap();
	}
	for worker in 0..5 {
		let count = City::num_specialists_of_type(&gs, city, worker);
		writeln!(actual, "worker_type {worker}: specialists={count}").unwrap();
	}
	writeln!(actual, "citizen_count={}", City::citizen_count(&gs, city)).unwrap();
	writeln!(actual, "idle_workers={}", City::idle_workers(&gs, city)).unwrap();
	for tile in 0..5 {
		let worker = City::citizen_on_working_tile(&gs, city, tile)
			.map_or_else(|| "none".to_string(), |z| gs.citizens[z].index.to_string());
		writeln!(actual, "tile {tile}: worker={worker}").unwrap();
	}
	writeln!(
		actual,
		"nationals_share={:.6}",
		City::nationals_share(&gs, city)
	)
	.unwrap();
	if generated {
		assert_eq!(rng.draws, 976, "scenario and citizen draws");
	}
	writeln!(actual, "rng={:#010x}", gs.game.random.state).unwrap();
}

fn queued_orders(city: &City) -> Vec<(i32, i32)> {
	(0..city.queue_count)
		.map(|i| {
			let order = city.queue[i as usize];
			(order.r#type, order.id)
		})
		.collect()
}

#[test]
fn generated_queue_operations() {
	let mut city = City::default();
	let mut rng = Lcg::new(0x482e_c691);
	let mut actual = String::new();
	for step in 0..60 {
		let op = rng.next() % 3;
		let kind = (1 + rng.next() % 2) as i32;
		let id = (rng.next() % 6) as i32;
		let index = (rng.next() % 11) as i32 - 1;
		write!(actual, "step={step} kind={kind} id={id} ").unwrap();
		if op == 0 {
			let insert = rng.next().is_multiple_of(2);
			let added = city.queue_add(kind, id, index, insert);
			write!(actual, "add index={index} insert={insert} added={added}").unwrap();
		} else if op == 1 && (0..City::QUEUE_CAPACITY).contains(&index) {
			let mode = (rng.next() % 2) as i32;
			city.queue_set(kind, id, index, mode);
			write!(actual, "set index={index} mode={mode}").unwrap();
		} else {
			write!(actual, "has={}", city.queue_has(kind, id)).unwrap();
		}
		// Inactive slots can retain an earlier order after a removal.
		let slots = city.queue.map(|order| (order.r#type, order.id));
		writeln!(actual, " count={} slots={slots:?}", city.queue_count).unwrap();
	}
	assert_eq!(rng.draws, 284, "production queue draws");
	crate::testing::assert_expected("queue.txt", &actual, include_str!("expected/queue.txt"));
}

#[test]
fn generated_improvement_updates() {
	let mut rng = Lcg::new(0x1692_b1f5);
	let mut bitmap = Bitmap::default();
	bitmap.init(200, true);
	let mut expected = [false; 256];
	for step in 0..300 {
		let index = (rng.next() % 256) as usize;
		let on = !rng.next().is_multiple_of(3);
		bitmap.set(index as i32, on);
		expected[index] = on;
		let probe = (rng.next() % 256) as usize;
		assert_eq!(
			bitmap.contains(probe as i32),
			expected[probe],
			"step {step}, bit {probe}"
		);
	}
	assert_eq!(rng.draws, 900, "bitmap draws");
	bitmap.init(77, false);
	assert_eq!((bitmap.bit_count, bitmap.byte_count), (77, 10));
	for (byte, bits) in expected.as_chunks::<8>().0.iter().enumerate() {
		let value = bits
			.iter()
			.enumerate()
			.fold(0u8, |v, (i, &on)| v | (u8::from(on) << i));
		assert_eq!(bitmap.bits[byte], value, "byte {byte} after resizing");
	}
}

#[test]
fn production_queue_adds_inserts_updates_and_removes() {
	let mut city = City::default();
	assert!(!city.queue_add(City::IMPROVEMENT, 9, -2, false));
	assert!(city.queue_add(City::IMPROVEMENT, 10, -1, false));
	assert!(city.queue_add(City::UNIT, 20, -1, false));
	assert_eq!(city.queue_count, 2);
	assert_eq!(
		queued_orders(&city),
		[(City::IMPROVEMENT, 10), (City::UNIT, 20)],
	);
	assert!(city.queue_has(City::IMPROVEMENT, 10));
	assert!(!city.queue_has(City::IMPROVEMENT, 20));

	assert!(!city.queue_add(City::IMPROVEMENT, 30, 0, false));
	assert!(city.queue_add(City::IMPROVEMENT, 30, 0, true));
	assert_eq!(
		queued_orders(&city),
		[
			(City::IMPROVEMENT, 30),
			(City::IMPROVEMENT, 10),
			(City::UNIT, 20)
		],
	);

	city.queue_set(City::UNIT, 40, 1, cities::QUEUE_PUT);
	assert_eq!(
		queued_orders(&city),
		[(City::IMPROVEMENT, 30), (City::UNIT, 40), (City::UNIT, 20)],
	);
	city.queue_set(City::IMPROVEMENT, 0, 1, cities::QUEUE_REMOVE);
	assert_eq!(
		queued_orders(&city),
		[(City::IMPROVEMENT, 30), (City::UNIT, 20)]
	);
	assert_eq!(city.queue_count, 2);

	city.queue_set(City::UNIT, 50, city.queue_count, cities::QUEUE_REMOVE);
	city.queue_set(City::UNIT, 50, -1, cities::QUEUE_REMOVE);
	city.queue_set(City::UNIT, 50, City::QUEUE_CAPACITY, cities::QUEUE_PUT);
	assert_eq!(
		queued_orders(&city),
		[(City::IMPROVEMENT, 30), (City::UNIT, 20)]
	);
}

#[test]
fn production_queue_enforces_its_capacity() {
	let mut city = City::default();
	for id in 0..City::QUEUE_CAPACITY {
		assert!(city.queue_add(City::IMPROVEMENT, id, -1, false));
	}
	assert_eq!(city.queue_count, City::QUEUE_CAPACITY);
	assert!(!city.queue_add(City::IMPROVEMENT, 99, -1, false));

	assert!(city.queue_add(City::IMPROVEMENT, 99, 4, true));
	assert_eq!(city.queue_count, City::QUEUE_CAPACITY);
	assert_eq!(
		queued_orders(&city),
		[
			(City::IMPROVEMENT, 0),
			(City::IMPROVEMENT, 1),
			(City::IMPROVEMENT, 2),
			(City::IMPROVEMENT, 3),
			(City::IMPROVEMENT, 99),
			(City::IMPROVEMENT, 4),
			(City::IMPROVEMENT, 5),
			(City::IMPROVEMENT, 6),
			(City::IMPROVEMENT, 7),
		],
	);

	assert!(city.queue_add(City::UNIT, 88, 20, true));
	assert_eq!(city.queue_count, City::QUEUE_CAPACITY);
	assert_eq!(queued_orders(&city).last(), Some(&(City::UNIT, 88)));
}

#[test]
fn ai_hurry_prices_match_expected() {
	let mut es = Box::new(EngineState::new());
	let mut gs = GameState::new(&mut es);
	let city = insert_city(&mut gs);
	gs.game.human_players = 0;

	let mut actual = String::from("Each prices array contains reasons 0 through 8.\n");
	for difficulty in 0..6 {
		gs.game.difficulty = difficulty;
		for n in [-3, 0, 1, 2, 3, 7, 24, 100] {
			for kind in 0..3 {
				let prices: Vec<i32> = (0..9)
					.map(|reason| City::ai_hurry_cost(&gs, city, n, kind, reason))
					.collect();
				let kind = match kind {
					0 => "gold",
					1 => "citizens",
					_ => "other",
				};
				writeln!(
					actual,
					"difficulty={difficulty} n={n} kind={kind}: prices={prices:?}"
				)
				.unwrap();
			}
		}
	}
	crate::testing::assert_expected(
		"ai_hurry_prices.txt",
		&actual,
		include_str!("expected/ai_hurry_prices.txt"),
	);
}

#[test]
fn a_persons_hurry_price_is_the_requested_amount() {
	let mut es = Box::new(EngineState::new());
	let mut gs = GameState::new(&mut es);
	let city = insert_city(&mut gs);
	gs.game.human_players = 0b10;

	for difficulty in 0..6 {
		gs.game.difficulty = difficulty;
		for n in [-3, 0, 1, 2, 3, 7, 24, 100] {
			for kind in 0..3 {
				for reason in 0..9 {
					assert_eq!(
						City::ai_hurry_cost(&gs, city, n, kind, reason),
						n,
						"difficulty={difficulty} n={n} kind={kind} reason={reason}",
					);
				}
			}
		}
	}
}

#[test]
fn improvement_bitmap_sets_clears_and_reinitializes() {
	let mut b = Bitmap::default();
	b.init(200, true);
	assert_eq!((b.bit_count, b.byte_count), (200, 25));
	assert_eq!(b.bits, [0; 32]);

	for i in [0, 7, 8, 199, 255] {
		b.set(i, true);
		assert!(b.contains(i), "bit {i}");
	}
	assert!(!b.contains(1));
	assert_eq!(b.bits[0], 0b1000_0001);
	assert_eq!(b.bits[1], 0b0000_0001);
	assert_eq!(b.bits[24], 0b1000_0000);
	assert_eq!(b.bits[31], 0b1000_0000);

	b.set(7, false);
	assert!(!b.contains(7));
	assert_eq!(b.bits[0], 0b0000_0001);
	b.init(77, false);
	assert_eq!((b.bit_count, b.byte_count), (77, 10));
	assert!(b.contains(0) && b.contains(8) && b.contains(199) && b.contains(255));

	b.init(77, true);
	assert_eq!((b.bit_count, b.byte_count), (77, 10));
	assert_eq!(b.bits, [0; 32]);
	b.init(-9, false);
	assert_eq!((b.bit_count, b.byte_count), (-9, 0));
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
