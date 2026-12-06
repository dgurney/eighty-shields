//! A city's disasters: the disease, its terrain's chance to infect it
//! each turn, the citizens it loses while it is diseased and the screen's
//! player's popup of it; and the meltdown of a nuclear plant in disorder.

use civ3_base::literals::source::str_meltdown;
use civ3_base::string;
use civ3_engine::graphics::snippets::text_param_string;

use crate::biq::building::Building;
use crate::city::{City, CityRef};
use crate::interface::{Popup, PopupEnd, PopupKind};
use crate::labels;
use crate::map::Tile;
use crate::map::map::neighbor_offset;
use crate::net::multiplayer::is_multiplayer;
use crate::player::Player;
use crate::player::player_names::leader_title;
use crate::scenario::Scenario;
use crate::state::{Cx, GameState, player, scenario};

string!(str_summary_disease = b"SUMMARY_DISEASE");
string!(str_verbose_disease_terrain = b"VERBOSE_DISEASE_TERRAIN");
string!(str_verbose_disease_unknown = b"VERBOSE_DISEASE_UNKNOWN");

const none: u32 = 0xFFFF_FFFF;
// The players' flag that the screen's player has seen the disease's popup,
// after which it hears of it in the map's messages.
const disease_told: u32 = 0x10;
// The multiplayer requests of the disease's and the meltdown's popups, which
// the network game shows later (mp_deferred_popup's kind).
const mp_request_disease: u32 = 4;
const mp_request_meltdown: u32 = 8;
// The tech that lets the cities of terrains that the cure spares escape
// their disease [guess: Medicine].
const disease_cure_tech: i32 = 8;
// The tiles of a city's area (neighbor_offset's 0 to 20), and the terrains
// the disease counts by.
const area_tiles: i32 = 21;
const terrain_slots: usize = 14;
// The terrains a disease's kind names in its popup: jungle's, and flood
// plain's where its terrain is none.
const jungle: i32 = 8;
const flood_plain: i32 = 4;

fn draw(gs: &mut GameState, range: i32) -> i32 {
	gs.game.random.draw(range as u32) & 0xffff
}

fn text(cx: &mut Cx<'_>, i: u32, s: &[u8]) {
	text_param_string(cx.es, i, s, none as i32, none as i32);
}

fn city_name(gs: &GameState, city: CityRef) -> Vec<u8> {
	gs.cities[city].name.view().to_vec()
}

/// A request of a network game's popup of the city: its kind, the city's id
/// and no other argument.
fn defer_popup(gs: &mut GameState, kind: u32, city: CityRef) {
	let id = gs.cities[city].id;
	let mp = &mut gs.mp_object;
	mp.deferred_popup = kind;
	mp.deferred_args[0] = id;
	for i in 1..4 {
		mp.deferred_args[i] = -1;
	}
}

/// The tile at an index the original computes inline from (x, y), as
/// tile_at's.
fn tile_index(gs: &GameState, x: i32, y: i32) -> i32 {
	let m = &gs.scenario.map;
	((((m.width >> 1) as u32).wrapping_mul(y as u32)).wrapping_add(x as u32 >> 1) & 0xffff) as i32
}

impl City {
	/// Its disease's turn (0x004b45a0). A diseased city of more than one
	/// citizen loses one, which the screen's player hears of (the popup the
	/// first time); then it recovers where a draw below 128 passes its size.
	/// Else each tile of its area that is of a terrain that causes disease
	/// counts toward its terrain, but those the cure spares where the owner
	/// has its tech; each counted tile draws, below 768 less 512 per cent of
	/// its terrain's strength, until one draws at most the city's size: then
	/// a city of more than one citizen is diseased (of kind 3) and loses one,
	/// as above.
	pub fn disease(cx: &mut Cx<'_>, city: CityRef) {
		let (mut dx, mut dy) = (0, 0);
		let screens = i32::from(cx.gs.cities[city].owner) == cx.ui.screen_player();
		let tell = |cx: &mut Cx<'_>| {
			let name = city_name(cx.gs, city);
			text(cx, 0, &name);
			let c = &cx.gs.cities[city];
			let (x, y) = (i32::from(c.x), i32::from(c.y));
			cx.ui
				.map_message(cx.gs, cx.es, x, y, str_summary_disease.get(), 1);
		};
		let told =
			|cx: &Cx<'_>| player(cx.gs, cx.ui.screen_player() as u32).flags & disease_told != 0;
		if cx.gs.cities[city].diseased != 0 {
			if cx.gs.cities[city].population.size > 1 {
				City::remove_population(cx, city, 1, -1, false);
				if screens {
					if told(cx) {
						tell(cx);
					} else {
						City::disease_popup(cx, city, 0, -1);
					}
				}
			}
			if draw(cx.gs, 0x80) > cx.gs.cities[city].population.size {
				let c = &mut cx.gs.cities[city];
				c.diseased = 0;
				c.disease_kind = 0;
			}
			return;
		}
		let mut counts = [0i32; terrain_slots];
		let mut total = 0;
		let gs = &*cx.gs;
		let m = &gs.scenario.map;
		for n in 0..area_tiles {
			neighbor_offset(n, &mut dx, &mut dy);
			let c = &gs.cities[city];
			let x = m.wrap_x((i32::from(c.x) as u32).wrapping_add(dx as u32) as i32);
			let y = m.wrap_y((i32::from(c.y) as u32).wrapping_add(dy as u32) as i32);
			if x < 0 || x >= m.width || y < 0 || y >= m.height {
				continue;
			}
			let t = m.tile(gs, tile_index(gs, x, y));
			if i32::from(gs.tiles[t].city_area) != c.id {
				continue;
			}
			let kind = gs.tiles[t].terrain_type();
			// The original's bound passes one past the last terrain,
			// reading past the scenario's 14 records and corrupting its
			// return address if counted; a terrain past the records causes
			// no disease.
			if kind < 0 || kind > gs.scenario.terrain_count {
				continue;
			}
			let Some(record) = gs
				.scenario
				.terrains
				.as_deref()
				.and_then(|t| t.get(kind as usize))
			else {
				continue;
			};
			if record.get_causes_disease() == 0 {
				continue;
			}
			let counted = kind as usize;
			if counted >= terrain_slots {
				continue;
			}
			counts[counted] += 1;
			total += 1;
		}
		let owner = i32::from(gs.cities[city].owner);
		if Player::has_tech(gs, owner, disease_cure_tech) {
			for (k, count) in counts.iter_mut().enumerate() {
				if k as i32 >= gs.scenario.terrain_count
					|| scenario::terrain(gs, k as i32).get_disease_cured() == 0
				{
					continue;
				}
				total -= *count;
				*count = 0;
			}
		}
		if total <= 0 {
			return;
		}
		for k in 0..terrain_slots {
			while counts[k] > 0 {
				if scenario::terrain(cx.gs, k as i32).get_disease_strength() <= 0 {
					counts[k] = 0;
					break;
				}
				// The original asks the strength again.
				let strength = scenario::terrain(cx.gs, k as i32).get_disease_strength();
				let odds = 0x300 - ((strength as u32) << 9) as i32 / 100;
				if draw(cx.gs, odds) <= cx.gs.cities[city].population.size {
					if cx.gs.cities[city].population.size <= 1 {
						return;
					}
					let c = &mut cx.gs.cities[city];
					c.diseased = 1;
					c.disease_kind = 3;
					if screens {
						if told(cx) && !is_multiplayer(cx.gs) {
							tell(cx);
						} else {
							City::disease_popup(cx, city, 0, k as i32);
						}
					}
					City::remove_population(cx, city, 1, -1, false);
					return;
				}
				counts[k] -= 1;
			}
		}
	}

	/// The screen's player's popup of its city's disease (0x004b40d0), of the
	/// disease's kind (City::disease_kind): of a cause not known, of jungle,
	/// or of `terrain` (flood plain's, or the word "Terrain", where it is -1),
	/// with the city's name, the leader's title and the era's name. A network
	/// game's request instead. Closed by OK, the map zooms to the city; the
	/// player is told of it from then on in the map's messages. The first
	/// argument is not read.
	pub fn disease_popup(cx: &mut Cx<'_>, city: CityRef, unread: u32, terrain: i32) {
		let own = i32::from(cx.gs.cities[city].owner);
		if own != cx.ui.screen_player() {
			return;
		}
		// Its test of a network game is before two of its pushes.
		if is_multiplayer(cx.gs) {
			defer_popup(cx.gs, mp_request_disease, city);
			return;
		}
		let name = city_name(cx.gs, city);
		text(cx, 0, &name);
		let government = player(cx.gs, own as u32).government;
		let gender = Player::leader_gender(cx.gs, own);
		let title = leader_title(cx, government, gender).to_vec();
		text(cx, 1, &title);
		let era = player(cx.gs, own as u32).era;
		let researcher = Scenario::researcher_name(cx, era as u32).to_vec();
		text(cx, 2, &researcher);
		cx.es.temp_str.data_mut()[0] = 0;
		let terrain_text = |cx: &mut Cx<'_>, t: i32| {
			let name = scenario::terrain(cx.gs, t).get_name().to_vec();
			text(cx, 3, &name);
		};
		let key = match cx.gs.cities[city].disease_kind {
			0 => Some(str_verbose_disease_unknown.get()),
			1 => {
				terrain_text(cx, jungle);
				Some(str_verbose_disease_terrain.get())
			}
			2 => {
				terrain_text(cx, if terrain == -1 { flood_plain } else { terrain });
				Some(str_verbose_disease_terrain.get())
			}
			3 => {
				if terrain != -1 {
					terrain_text(cx, terrain);
				} else if let Some(label) = crate::state::labels::get(cx.gs, cx.es, labels::terrain)
				{
					let label = label.to_vec();
					text(cx, 3, &label);
				}
				Some(str_verbose_disease_terrain.get())
			}
			_ => None,
		};
		if let Some(key) = key {
			cx.es.temp_str.assign(key);
		}
		let mut popup = Popup::new(cx, PopupKind::own);
		let key = cx.es.temp_str.view().to_vec();
		popup.text(cx, &key, none as i32, None, 0);
		if popup.show(cx) as u32 == 0 {
			cx.gs.zoom_to_city = 1;
		}
		let screen = cx.ui.screen_player();
		cx.gs.players[screen as usize].flags |= disease_told;
		popup.end(cx, PopupEnd::destruct);
		popup.release(cx);
	}

	/// Its nuclear plants' meltdown (0x004b4970): in disorder, each of its
	/// nuclear plants (buildings it has, not obsolete, that melt down) draws
	/// below 100 until one draws under 10: then the world counts a nuclear
	/// event, the city loses half its citizens (rounded down) and each of its
	/// eight neighbouring land tiles is polluted; the screen's player sees
	/// MELTDOWN (OK zooms to the city), a network game's request instead.
	pub fn meltdown(cx: &mut Cx<'_>, city: CityRef) {
		if cx.gs.cities[city].status & 1 == 0 {
			return;
		}
		let gs = &mut *cx.gs;
		let mut plants = 0;
		let mut b = 0;
		while b < gs.scenario.building_count {
			if City::has_improvement(gs, city, b, true)
				&& !City::improvement_obsolete(gs, city, b)
				&& scenario::building(gs, b).flags & Building::melts_down != 0
			{
				plants += 1;
			}
			b += 1;
		}
		let mut melts = false;
		let mut k = 0;
		while k < plants && !melts {
			melts = draw(gs, 100) < 10;
			k += 1;
		}
		if !melts {
			return;
		}
		gs.game.nuclear_events += 1;
		let size = gs.cities[city].population.size;
		if size / 2 < size {
			City::remove_population(cx, city, size / 2, -1, true);
		}
		{
			let (mut dx, mut dy) = (0, 0);
			for n in 1..9 {
				neighbor_offset(n, &mut dx, &mut dy);
				let gs = &*cx.gs;
				let m = &gs.scenario.map;
				let c = &gs.cities[city];
				let x = m.wrap_x((i32::from(c.x) as u32).wrapping_add(dx as u32) as i32);
				let y = m.wrap_y((i32::from(c.y) as u32).wrapping_add(dy as u32) as i32);
				if x < 0 || x >= m.width || y < 0 || y >= m.height {
					continue;
				}
				let t = m.tile(gs, tile_index(gs, x, y));
				if gs.tiles[t].is_water() != 0 {
					continue;
				}
				Tile::set_flags(cx, t, 0, Tile::pollution, x, y);
			}
		}
		if i32::from(cx.gs.cities[city].owner) != cx.ui.screen_player() {
			return;
		}
		if is_multiplayer(cx.gs) {
			defer_popup(cx.gs, mp_request_meltdown, city);
			return;
		}
		let mut popup = Popup::new(cx, PopupKind::own);
		let name = city_name(cx.gs, city);
		text(cx, 0, &name);
		popup.text(cx, str_meltdown.get(), -1, None, 0);
		if popup.show(cx) as u32 == 1 {
			cx.gs.zoom_to_city = 1;
		}
		popup.end(cx, PopupEnd::destruct);
		popup.release(cx);
	}
}
