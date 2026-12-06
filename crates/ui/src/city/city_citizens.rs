//! A city's citizens as the city screen and the domestic advisor change
//! them: a tile of its area worked or let go, a specialist's type cycled,
//! and a citizen's menu (made a specialist, or drafted). In a network game
//! the changes go to the host as messages instead. While the governor
//! manages the citizens (the city's governor bit 1), the player is asked to
//! take them over first.

use civ3_engine::graphics::snippets::text_param_string;
use civ3_engine::regions::WindowId;
use civ3_game::city::{Citizen, CitizenRef, City, CityRef};
use civ3_game::labels;
use civ3_game::map::map::neighbor_offset;
use civ3_game::net::multiplayer::is_multiplayer;
use civ3_game::player::Player;
use civ3_game::state::{GameState, labels as label_text};

use crate::context_menu::ContextMenu;
use crate::dispatch;
use crate::engine::graphics::snippets::process_text_snippet;
use crate::net::senders::{send_city_citizens, send_specialist_type};
use crate::popup::popup::get_popup_form;
use crate::popup::{GamePopup, Popup, PopupChoices};
use crate::state::UiCx;

civ3_base::string!(str_cancel_governor_citizens = b"CANCELGOVCITIZENS");

fn default_citizen(gs: &GameState) -> i32 {
	gs.scenario.default_citizen
}

fn citizen_kinds(gs: &GameState) -> i32 {
	gs.scenario.citizen_count
}

fn citizen_kind(gs: &GameState, t: i32) -> &civ3_game::biq::citizen::Citizen {
	civ3_game::state::scenario::record(&gs.scenario.citizens, t)
}

fn is_specialist(gs: &GameState, z: CitizenRef) -> bool {
	Citizen::is_specialist(gs, z)
}

/// Whether the city's owner knows the advance that the citizen kind needs.
fn can_be(gs: &GameState, city: CityRef, t: i32) -> bool {
	let owner = i32::from(gs.cities[city].owner);
	Player::has_tech(gs, owner, citizen_kind(gs, t).required_tech)
}

/// The citizen of slot `k` of the city's, or none.
fn citizen_at(gs: &GameState, city: CityRef, k: i32) -> Option<CitizenRef> {
	gs.cities[city].citizens.object(k)
}

/// The first citizen who works the tile `index`, of those who neither
/// resist nor specialize, or none.
fn worker_of(gs: &GameState, city: CityRef, index: i32) -> Option<CitizenRef> {
	for k in 0..=gs.cities[city].citizens.last {
		let Some(z) = citizen_at(gs, city, k) else {
			continue;
		};
		if gs.citizens[z].status != 0 || is_specialist(gs, z) {
			continue;
		}
		if u32::from(gs.citizens[z].tile) == index as u32 {
			return Some(z);
		}
	}
	None
}

/// The citizen who works the tile `index` let go of it: the first one of
/// all whose tile it is, the tile no longer worked, and the city's yields
/// recomputed (by `recompute`) where one did. Whether one did.
fn let_go(
	gs: &mut GameState,
	city: CityRef,
	index: i32,
	recompute: impl FnOnce(&mut GameState),
) -> bool {
	for k in 0..=gs.cities[city].citizens.last {
		let Some(z) = citizen_at(gs, city, k) else {
			continue;
		};
		if u32::from(gs.citizens[z].tile) != index as u32 {
			continue;
		}
		gs.citizens[z].tile = 0;
		City::set_tile_worked(gs, city, index, false);
		recompute(gs);
		return true;
	}
	false
}

/// The food the city's citizens eat and its surplus, then its other yields
/// and its happiness, after a citizen's kind changed: what its tiles give
/// in disorder (status bit 1), else its size less the citizens counted by
/// `resisting`, times the food per citizen.
fn recompute_after_kind(
	gs: &mut GameState,
	city: CityRef,
	resisting: impl FnOnce(&GameState) -> i32,
) {
	if gs.cities[city].status & City::civil_disorder != 0 {
		let c = &mut gs.cities[city];
		c.yields[City::food_eaten as usize] = c.tile_yields[0];
	} else {
		let size = gs.cities[city].population.size;
		let food = (size - resisting(gs)) * gs.scenario.rules.food_per_citizen;
		gs.cities[city].yields[City::food_eaten as usize] = food;
	}
	let c = &mut gs.cities[city];
	c.yields[City::food_surplus as usize] = c.tile_yields[0] - c.yields[City::food_eaten as usize];
	City::recompute_production(gs, city);
	City::recompute_commerce(gs, city);
	City::recompute_happiness(gs, city);
}

/// A citizen made of kind `t`: a specialist's mood where it is not the
/// default kind.
fn set_kind(gs: &mut GameState, z: CitizenRef, t: i32) {
	gs.citizens[z].worker_type = t;
	if t != default_citizen(gs) {
		gs.citizens[z].mood = Citizen::specialist;
	}
}

/// The question whether the player takes the citizens over from the
/// governor, a game popup of the caller's frame (CANCELGOVCITIZENS): its
/// choice.
fn ask_governor(cx: &mut UiCx<'_>) -> i32 {
	let popup = cx.ui.windows.make::<GamePopup>(cx.es).id;
	GamePopup::construct(cx, popup);
	let script = cx.ui.script_path.view().to_vec();
	dispatch::set_script_text(
		cx,
		popup,
		&script,
		str_cancel_governor_citizens.get(),
		-1,
		None,
		0,
		None,
	);
	let choice = Popup::show(cx, popup, 0, None);
	GamePopup::destruct(cx, popup);
	cx.ui.windows.free(cx.es, popup);
	choice
}

const governs_citizens: u32 = 1;

/// The tile `index` of the city's area (0 its own) toggled (0x004bb950):
/// nothing off the map. The governor's control of the citizens given up,
/// unless the player keeps it (a network game asks no one). The city's own
/// tile reassigns the citizens. A tile it works: its first worker (of those
/// who neither resist nor specialize) made a specialist of the best kind,
/// or none. A tile no city works, which the city controls: the tile it
/// gives up first let go of by its worker (its yields recomputed) where it
/// has no specialists, else its specialists reset; then its citizens set to
/// work the tile.
pub fn city_toggle_tile(cx: &mut UiCx<'_>, city: CityRef, index: i32) {
	// The tile's offset.
	let (mut dx, mut dy) = (0, 0);
	neighbor_offset(index, &mut dx, &mut dy);
	let m = &cx.gs.scenario.map;
	let x = m.wrap_x(i32::from(cx.gs.cities[city].x) + dx);
	let y = m.wrap_y(i32::from(cx.gs.cities[city].y) + dy);
	if x < 0 || x >= m.width || y < 0 || y >= m.height {
		return;
	}
	if cx.gs.cities[city].governor & governs_citizens != 0 {
		if !is_multiplayer(cx.gs) && ask_governor(cx) == 1 {
			return;
		}
		cx.gs.cities[city].governor &= !governs_citizens;
	}
	if index == 0 {
		City::assign_citizens(cx.gs, city, 1);
		return;
	}
	let tile = cx.gs.scenario.map.tile_at(cx.gs, x, y);
	if i32::from(cx.gs.tiles[tile].city_area) == cx.gs.cities[city].id {
		let worker = worker_of(cx.gs, city, index);
		City::make_specialist(cx.gs, city, worker, -1);
		return;
	}
	let tile = cx.gs.scenario.map.tile_at(cx.gs, x, y);
	if cx.gs.tiles[tile].city_area != -1 {
		return;
	}
	if !City::controls_tile(cx.gs, city, index, true) {
		return;
	}
	if cx.gs.cities[city].population.specialists == 0 {
		let spare = City::worst_worked_tile(cx.gs, city);
		if spare == 0 {
			return;
		}
		let_go(cx.gs, city, spare, |gs| {
			City::recompute_food_and_yields(gs, city)
		});
	} else {
		City::reset_specialists(cx.gs, city, 1, -1);
	}
	City::start_working_tile(cx.gs, city, index);
}

/// A specialist's kind cycled (0x004bed80; the pointer's place unused, the
/// citizen and the form shown): nothing for a citizen of the default kind.
/// The governor's control of the citizens given up, unless the player keeps
/// it (outside a network game, the bit cleared). The next kind after the
/// citizen's, round the kinds but the last, that is not the default and the
/// owner can have: in a network game sent to the host; else the citizen's,
/// the food its citizens eat (less the resisting ones), its yields and
/// happiness recomputed, and the form refreshed. Whether a kind was found,
/// which no caller reads.
pub fn city_cycle_specialist_type(
	cx: &mut UiCx<'_>,
	city: CityRef,
	x: i32,
	y: i32,
	citizen: CitizenRef,
	form: Option<WindowId>,
) -> bool {
	if !is_specialist(cx.gs, citizen) {
		return false;
	}
	if cx.gs.cities[city].governor & governs_citizens != 0 {
		if ask_governor(cx) == 1 {
			return false;
		}
		if !is_multiplayer(cx.gs) {
			cx.gs.cities[city].governor &= !governs_citizens;
		}
	}
	for k in 0..citizen_kinds(cx.gs) - 1 {
		let kinds = citizen_kinds(cx.gs);
		// At least two kinds, as the loop runs.
		let t = (cx.gs.citizens[citizen].worker_type as u32 + k as u32 + 1) as i32 % kinds;
		if t == default_citizen(cx.gs) || !can_be(cx.gs, city, t) {
			continue;
		}
		if is_multiplayer(cx.gs) {
			let (index, id) = (cx.gs.citizens[citizen].index, cx.gs.cities[city].id);
			send_specialist_type(cx, index, id, t);
			return true;
		}
		cx.gs.citizens[citizen].worker_type = t;
		if t != default_citizen(cx.gs) {
			cx.gs.citizens[citizen].mood = Citizen::specialist;
		}
		recompute_after_kind(cx.gs, city, |gs| {
			let mut resisting = 0;
			for i in 0..=gs.cities[city].citizens.last {
				if let Some(z) = citizen_at(gs, city, i)
					&& gs.citizens[z].status != 0
				{
					resisting += 1;
				}
			}
			resisting
		});
		if let Some(form) = form {
			dispatch::refresh(cx, form);
		}
		return true;
	}
	false
}

/// A citizen's menu (0x004bf080; the pointer's place, the citizen and
/// whether to offer its conversion), on the popup form: its conversion to a
/// specialist where offered to one who does not resist, and its draft where
/// the city can draft it. A draft: in a network game sent to the host, else
/// the city's. A conversion: the popup of the kinds (but the citizen's and
/// the default) that the owner can have. A specialist of the kind chosen:
/// sent to the host, or its kind and the city's yields. A worker: the
/// city's worker of the tile it gives up first made a specialist of the
/// kind (sent to the host where it is another than the citizen): the
/// citizen when it is that worker; else the two let go of their tiles (the
/// city's food, yields and happiness recomputed), the citizen made the
/// specialist, and the citizen's tile taken by the first worker without one
/// (the city's yields recomputed).
pub fn city_citizen_menu(
	cx: &mut UiCx<'_>,
	city: CityRef,
	x: i32,
	y: i32,
	citizen: CitizenRef,
	offer: bool,
) {
	// The context menu, a window of the caller's frame.
	let menu = cx.ui.windows.make::<ContextMenu>(cx.es).id;
	ContextMenu::construct(cx, menu);
	citizen_menu(cx, city, x, y, citizen, offer, menu);
	ContextMenu::destruct(cx, menu);
	cx.ui.windows.free(cx.es, menu);
}

fn citizen_menu(
	cx: &mut UiCx<'_>,
	city: CityRef,
	x: i32,
	y: i32,
	citizen: CitizenRef,
	offer: bool,
	menu: WindowId,
) {
	const convert: i32 = 6;
	const draft: i32 = 7;
	let label = |cx: &UiCx<'_>, at: u32| label_text::get(cx.gs, cx.es, at).map(|t| t.to_vec());
	let recompute_food = |gs: &mut GameState| {
		City::update_food_consumption(gs, city);
		City::recompute_production(gs, city);
		City::recompute_commerce(gs, city);
		City::recompute_happiness(gs, city);
	};
	let popup = get_popup_form(cx);
	ContextMenu::create_menu(cx, menu, None);
	let mut items = 0;
	if offer && cx.gs.citizens[citizen].status == 0 {
		let text = label(cx, labels::convert_to_specialist);
		ContextMenu::add_item(cx, menu, convert, text.as_deref(), false, None);
		items = 1;
	}
	if City::can_draft(cx.gs, city, Some(citizen)) {
		let text = label(cx, labels::draft_citizen);
		ContextMenu::add_item(cx, menu, draft, text.as_deref(), false, None);
		items += 1;
	}
	if items == 0 {
		return;
	}
	ContextMenu::run_at(cx, menu, x, y, None);
	let row = ContextMenu::get_chosen(cx, menu);
	let chosen = if row < ContextMenu::capacity && row >= 0 {
		cx.ui
			.windows
			.part::<ContextMenu>(menu)
			.items
			.get(row as usize)
			.map_or(-1, |item| item.id)
	} else {
		-1
	};
	let city_id = cx.gs.cities[city].id;
	if chosen == draft {
		if is_multiplayer(cx.gs) {
			send_city_citizens(cx, city_id, -1, -1, -1, 0);
		} else {
			City::draft(&mut cx.rules(), city);
		}
		return;
	}
	if chosen != convert {
		return;
	}
	Popup::clear_choices(cx, popup, 0x40, 0);
	let title = label(cx, labels::select_specialist);
	Popup::set_title(cx, popup, title.as_deref());
	for t in 0..citizen_kinds(cx.gs) {
		if cx.gs.citizens[citizen].worker_type == t
			|| default_citizen(cx.gs) == t
			|| !can_be(cx.gs, city, t)
		{
			continue;
		}
		let name = citizen_kind(cx.gs, t).name.view().to_vec();
		let choices = Popup::choices(cx, popup);
		PopupChoices::add_choice(cx, choices, Some(&name), t);
	}
	let kind = Popup::show(cx, popup, 0, None);
	if kind < 0 {
		return;
	}
	if is_specialist(cx.gs, citizen) {
		if is_multiplayer(cx.gs) {
			let index = cx.gs.citizens[citizen].index;
			send_city_citizens(cx, city_id, kind, index, -1, 1);
			return;
		}
		set_kind(cx.gs, citizen, kind);
		recompute_after_kind(cx.gs, city, |gs| City::resisting_citizens(gs, city, -1));
		return;
	}
	let spare = City::worst_worked_tile(cx.gs, city);
	let Some(worker) = worker_of(cx.gs, city, spare) else {
		return;
	};
	let network = is_multiplayer(cx.gs);
	if worker == citizen {
		if network {
			let index = cx.gs.citizens[worker].index;
			send_city_citizens(cx, city_id, kind, -1, index, 0);
		} else {
			City::make_specialist(cx.gs, city, Some(worker), kind);
		}
		return;
	}
	if network {
		let (index, worker_index) = (cx.gs.citizens[citizen].index, cx.gs.citizens[worker].index);
		send_city_citizens(cx, city_id, kind, index, worker_index, 0);
		return;
	}
	let freed = i32::from(cx.gs.citizens[citizen].tile);
	if freed != 0 {
		let_go(cx.gs, city, freed, recompute_food);
	}
	City::make_specialist(cx.gs, city, Some(citizen), kind);
	let other = i32::from(cx.gs.citizens[worker].tile);
	if other != 0 {
		let_go(cx.gs, city, other, recompute_food);
	}
	for k in 0..=cx.gs.cities[city].citizens.last {
		let Some(z) = citizen_at(cx.gs, city, k) else {
			continue;
		};
		if cx.gs.citizens[z].status != 0 || is_specialist(cx.gs, z) || cx.gs.citizens[z].tile != 0 {
			continue;
		}
		cx.gs.citizens[z].tile = freed as u8;
		City::set_tile_worked(cx.gs, city, freed, true);
		City::recompute_food_and_yields(cx.gs, city);
		break;
	}
}

/// The citizen's tip (0x004abce0): its kind's name and its nation's in the
/// citizens' art's template of its mood, or a specialist's. A kind past the
/// scenario's (an edited save's) has no name, and a nation no player plays
/// (or a race past the scenario's civilizations) no formal name, where the
/// original reads past their arrays.
pub fn citizen_set_tip(cx: &mut UiCx<'_>, z: CitizenRef) {
	const specialist_template: usize = 4;
	const none: i32 = -1;
	cx.gs.citizens[z].tip[0] = 0;
	let (worker_type, race, mood) = {
		let c = &cx.gs.citizens[z];
		(c.worker_type, c.race, c.mood)
	};
	let name = cx
		.gs
		.scenario
		.citizens
		.as_ref()
		.and_then(|kinds| kinds.get(worker_type as u32 as usize))
		.map_or(Vec::new(), |kind| kind.name.view().to_vec());
	text_param_string(cx.es, 0, &name, none, none);
	let q = cx
		.gs
		.scenario
		.civilizations
		.as_ref()
		.and_then(|civs| civs.get(race as u32 as usize))
		.map_or(-1, |civ| civ.player(cx.gs));
	let formal = if cx.gs.players.get(q as u32 as usize).is_some() {
		Player::civ_formal_name(&mut cx.rules(), q)
	} else {
		Vec::new()
	};
	text_param_string(cx.es, 1, &formal, none, none);
	let k = if worker_type != default_citizen(cx.gs) {
		specialist_template
	} else {
		mood as usize
	};
	let template = cx.ui.citizen_art.description_templates[k].view().to_vec();
	let mut tip = cx.gs.citizens[z].tip;
	process_text_snippet(cx, &template, tip.data_mut());
	cx.gs.citizens[z].tip = tip;
}
