//! The citizens' queries, their resistance and assimilation.

use crate::city::city_culture::opinion;
use crate::city::{Citizen, CitizenRef, City, CityRef, nation_of};
use civ3_base::literals::source::float_1;

use crate::state::{Cx, GameState, player, scenario};

/// The city's citizens that `counts` takes.
pub(crate) fn count_if(gs: &GameState, city: CityRef, counts: impl Fn(&Citizen) -> bool) -> i32 {
	let zs = &gs.cities[city].citizens;
	let mut n = 0;
	let mut i = 0;
	while i <= zs.last {
		if let Some(z) = zs.object(i)
			&& counts(&gs.citizens[z])
		{
			n += 1;
		}
		i += 1;
	}
	n
}

const percent: i32 = 100;

fn culture_total(gs: &GameState, p: i32) -> i32 {
	player(gs, p as u32).culture.total
}

/// The player of the citizen's nation, or -1 where no player plays it.
fn nation(gs: &GameState, z: CitizenRef) -> i32 {
	nation_of(gs, gs.citizens[z].race)
}

fn owner_of(gs: &GameState, z: CitizenRef) -> i32 {
	let id = gs.citizens[z].city_id;
	let city = gs.city_list.object(id).unwrap_or_else(|| {
		civ3_core::log::fatal(format_args!(
			"a citizen of city {id}, which is not in the list"
		))
	});
	i32::from(gs.cities[city].owner)
}

fn draw(gs: &mut GameState, n: i32) -> i32 {
	gs.game.random.draw(n as u32) & 0xFFFF
}

impl Citizen {
	/// Whether it is a specialist: of another CTZN record than the
	/// scenario's default citizen.
	pub fn is_specialist(gs: &GameState, citizen: CitizenRef) -> bool {
		gs.citizens[citizen].worker_type != gs.scenario.default_citizen
	}

	/// Its resistance anew, `first` for one just conquered, and its status
	/// after: a citizen of another nation than its city's owner's resists by
	/// a draw against the culture's chance and the governments' modifier,
	/// where its nation has a city and is at war with the owner.
	///
	/// A nation that no player plays has no city and no war, where the
	/// original reads the player before the players.
	pub fn update_resistance(cx: &mut Cx<'_>, citizen: CitizenRef, first: bool) -> u8 {
		let gs = &mut *cx.gs;
		let z = &gs.citizens[citizen];
		let mut resists = false;
		if z.owner_turn != -1 && z.owner_race >= 0 {
			let p = nation(gs, citizen);
			let owner = owner_of(gs, citizen);
			if p != -1
				&& player(gs, p as u32).city_count > 0
				&& player(gs, owner as u32).at_war[p as usize] != 0
			{
				let unused = gs.unknown_00a2a7e8;
				let (mine, theirs) = (culture_total(gs, owner), culture_total(gs, p));
				let level = opinion(gs, unused, mine, theirs);
				let record = scenario::record(&gs.scenario.cultures, level);
				let chance = if first {
					record.initial_resistance_chance
				} else {
					record.continued_resistance_chance
				};
				let own_gov = scenario::government(gs, player(gs, owner as u32).government);
				let modifier =
					scenario::record(&own_gov.relations, player(gs, p as u32).government)
						.resistance_modifier;
				resists = draw(gs, percent) < modifier + chance;
			}
		}
		Citizen::set_resisting(cx, citizen, resists);
		cx.gs.citizens[citizen].status
	}

	/// Its taking of its owner's race: a citizen of another nation that does
	/// not resist, under its owner longer than it was of its race before, of
	/// an owner of more culture than its nation's, by a draw below the
	/// government's assimilation.
	///
	/// A nation that no player plays has no culture, where the original
	/// reads the player before the players.
	pub fn assimilate(gs: &mut GameState, citizen: CitizenRef) -> bool {
		let z = &gs.citizens[citizen];
		if z.owner_turn == -1 || z.owner_race < 0 {
			return false;
		}
		let p = nation(gs, citizen);
		let owner = owner_of(gs, citizen);
		let z = &gs.citizens[citizen];
		if z.status != 0 {
			return false;
		}
		let turn = gs.game.turn;
		if turn - z.owner_turn <= z.owner_turn - z.race_turn {
			return false;
		}
		let theirs = if p == -1 { 0 } else { culture_total(gs, p) };
		if culture_total(gs, owner) <= theirs {
			return false;
		}
		let gov = player(gs, owner as u32).government;
		if draw(gs, percent) >= scenario::government(gs, gov).assimilation {
			return false;
		}
		let turn = gs.game.turn;
		let z = &mut gs.citizens[citizen];
		z.race = z.owner_race;
		z.race_turn = turn;
		z.owner_race = -1;
		z.owner_turn = -1;
		true
	}
}

impl City {
	/// Its citizens that resist, of a race or of any (-1).
	pub fn resisting_citizens(gs: &GameState, city: CityRef, race: i32) -> i32 {
		count_if(gs, city, |z| {
			z.status != 0 && (race == -1 || z.race == race)
		})
	}

	/// All of its citizens.
	pub fn citizen_count(gs: &GameState, city: CityRef) -> i32 {
		count_if(gs, city, |_| true)
	}

	/// Its citizens of a race.
	pub fn count_citizens_of_race(gs: &GameState, city: CityRef, race: i32) -> i32 {
		count_if(gs, city, |z| z.race == race)
	}

	/// Its specialists of a CTZN record.
	pub fn specialists_of(gs: &mut GameState, city: CityRef, worker_type: i32) -> i32 {
		let default = gs.scenario.default_citizen;
		count_if(gs, city, |z| {
			z.worker_type != default && z.worker_type == worker_type
		})
	}

	/// Its citizens in a mood (Citizen's moods).
	pub fn citizens_in_mood(gs: &GameState, city: CityRef, mood: i32) -> i32 {
		count_if(gs, city, |z| z.mood == mood)
	}

	/// Its workers that work no tile, neither resisting nor specialists.
	pub fn idle_workers(gs: &mut GameState, city: CityRef) -> i32 {
		let default = gs.scenario.default_citizen;
		count_if(gs, city, |z| {
			z.status == 0 && z.worker_type == default && z.tile == 0
		})
	}

	/// The citizen that works the city's tile `tile` (an index of its 21),
	/// one of its workers that are no specialists, or none.
	pub fn worker_of_tile(gs: &mut GameState, city: CityRef, tile: u32) -> Option<CitizenRef> {
		let zs = &gs.cities[city].citizens;
		let mut i = 0;
		while i <= zs.last {
			if let Some(z) = zs.object(i) {
				let c = &gs.citizens[z];
				if c.status == 0 && !Citizen::is_specialist(gs, z) && u32::from(c.tile) == tile {
					return Some(z);
				}
			}
			i += 1;
		}
		None
	}

	/// Its citizens of its owner's race over all of them, 1 for none.
	pub fn nationals_share(gs: &mut GameState, city: CityRef) -> f64 {
		let race = player(gs, u32::from(gs.cities[city].owner)).race;
		let nationals = count_if(gs, city, |z| z.race == race);
		let all = count_if(gs, city, |_| true);
		if all <= 0 {
			return f64::from(*float_1.get());
		}
		f64::from(nationals) / f64::from(all)
	}
}
