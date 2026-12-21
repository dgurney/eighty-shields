//! A city's parts as the screens draw them (`crate::city_draw`): its
//! citizens' heads, by mood, and the one under a point, which the city screen
//! and the domestic advisor share; its shields' icons, which the city screen
//! draws; the units on its tile, which the city screen and the military
//! advisor draw; its HUD icons and its framed picture, which the map draws.

use civ3_engine::flc::SpriteRef;
use civ3_engine::pcx::Buffer;
use civ3_engine::regions::UiRect;
use civ3_game::biq::building::Building;
use civ3_game::biq::unit_type::UnitPrototype;
use civ3_game::city::{Citizen, CitizenRef, City, CityRef};
use civ3_game::game::clamp_int;
use civ3_game::player::Espionage;
use civ3_game::player::Leader;
use civ3_game::state::units::Stack;
use civ3_game::state::{GameState, player, scenario};
use civ3_game::unit::Unit;
use civ3_game::unit::unit_screens::icon_index;

use crate::city::city_form_methods::{player_palette, recolour_icon};
use crate::controls::ui_styles::font_get;
use crate::engine::form::{GraphicWindow, SurfaceAt};
use crate::main_screen::Console;
use crate::map::unit_strength::unit_draw_health_bar;
use crate::state::{EngineCalls, InterfaceState, UiCx};

pub mod source_literals {
	pub const CITIZEN_HEAD_WIDTH: i32 = 49;
}

use source_literals::CITIZEN_HEAD_WIDTH;

/// The sprites of domestic_icons (the city screen's icons from its second)
/// that the city's drawing takes, by their index (the domestic advisor's
/// luxury_icon is the 11th): a citizen's luxury, construction, tax, science
/// and corruption, and a shield wasted and kept.
mod domestic_icon {
	pub const SHIELD_ICON: usize = 3;
	pub const WASTED_SHIELD_ICON: usize = 4;
	pub const LUXURY_ICON: usize = 11;
	pub const CONSTRUCTION_ICON: usize = 12;
	/// tourism_icon
	pub const TAX_ICON: usize = 13;
	pub const SCIENCE_ICON: usize = 15;
	/// maintenance_icon
	pub const CORRUPTION_ICON: usize = 16;
	/// happy_icon
	pub const HAPPY_ICON: usize = 18;
}

/// domestic_icons()[k]: the city screen's icon k + 1.
fn domestic_icon(ui: &InterfaceState, k: usize) -> SpriteRef {
	ui.windows
		.part::<crate::city_form::CityManagementWindow>(ui.city_management.id)
		.icons[1 + k]
		.0
}

/// The step between `count` icons `width` wide in `room`: the width, or
/// where they would overflow it, what fits them, at least 1 and at most
/// the width.
fn squeezed(count: i32, width: i32, room: i32) -> i32 {
	if count < 2 || count * width <= room {
		return width;
	}
	clamp_int((room - width) / (count - 1), 1, width)
}

/// The scenario's civilization `race`, none past its records.
fn civilization(gs: &GameState, race: i32) -> Option<&civ3_game::biq::civilization::GameRace> {
	gs.scenario
		.civilizations
		.as_ref()?
		.get(race as u32 as usize)
}

/// The citizen in slot `i` of the city's list, as the original inlines the
/// lookup (`TrashArray::object`).
fn citizen_in(gs: &GameState, city: CityRef, i: i32) -> Option<CitizenRef> {
	gs.cities[city].citizens.object(i)
}

/// `f` with the surface at `at` (none for none) and the engine's calls.
fn with_dest<T>(
	cx: &mut UiCx<'_>,
	at: Option<SurfaceAt>,
	f: impl FnOnce(&mut EngineCalls<'_>, Option<&Buffer>) -> T,
) -> T {
	cx.engine(|calls, ui| match at {
		None => f(calls, None),
		Some(SurfaceAt::Engine(surface)) => {
			calls.with_surface(surface, |calls, d| f(calls, Some(d)))
		}
		Some(SurfaceAt::Form(form)) => {
			f(calls, Some(&ui.windows.part::<GraphicWindow>(form).surface))
		}
	})
}

/// A sprite drawn onto the surface at `at` (`Sprite::draw`).
fn draw(cx: &mut UiCx<'_>, sprite: SpriteRef, at: Option<SurfaceAt>, x: i32, y: i32) {
	let mut s = std::mem::take(&mut cx.es.sprites[sprite]);
	with_dest(cx, at, |calls, dest| {
		s.draw(calls, dest, x as u32, y as u32, None);
	});
	cx.es.sprites[sprite] = s;
}

/// The citizens' heads (0x004bf660), grouped by mood from happy to the
/// specialists with a head's gap between the groups, from the left of
/// `rect`, each centred on its height and squeezed together where the
/// citizens and the four gaps would overflow it; each in the colours of its
/// race's player. With `compact` 0, a citizen that does not resist has its
/// worker type's luxury, science and tax icons below it, its construction
/// icons where the city builds an improvement, and its corruption icons.
pub fn city_draw_population(
	cx: &mut UiCx<'_>,
	city: CityRef,
	surface: Option<SurfaceAt>,
	rect: &mut UiRect,
	compact: u8,
) {
	let city_screen =
		matches!(surface, Some(SurfaceAt::Form(id)) if id == cx.ui.city_management.id);
	if city_screen && let Some(phone) = &mut cx.ui.phone {
		phone.city.population.clear();
	}
	// The colours of a head's palette, where the original's frame has them.
	let mut colours = [0u8; 0x300];
	let head = CITIZEN_HEAD_WIDTH;
	let size = cx.gs.cities[city].population.size;
	let step = squeezed(size + 4, head, rect.right - rect.left);
	let owner = u32::from(cx.gs.cities[city].owner);
	let mut at = 0;
	for mood in Citizen::HAPPY..=Citizen::SPECIALIST {
		let mut any = false;
		for k in 0..=cx.gs.cities[city].citizens.last {
			let Some(citizen) = citizen_in(cx.gs, city, k) else {
				continue;
			};
			let z = &cx.gs.citizens[citizen];
			if z.mood != mood {
				continue;
			}
			any = true;
			let (race, worker_type, z_mood, variant, status) =
				(z.race, z.worker_type, z.mood, z.head_variant, z.status);
			// A race past the scenario's civilizations is of no culture (the
			// heads' first) and no player's.
			let (culture_group, race_owner) = match civilization(cx.gs, race) {
				Some(civ) => (civ.culture_group, civ.player(cx.gs)),
				None => (0, -1),
			};
			let era = player(cx.gs, owner).era;
			let sprite = cx.ui.citizen_art.head_sprite(
				cx.gs.scenario.default_citizen,
				era as u32,
				worker_type as u32,
				z_mood as u32,
				variant as u32,
				culture_group,
			);
			// A nation that no player plays (`GameRace::player` -1)
			// keeps the head's own colours, where the original takes a
			// colour scheme from the memory before the players.
			if let Some(race_player) = cx.gs.players.get(race_owner as u32 as usize) {
				let palette = player_palette(cx, race_player.colour);
				recolour_icon(cx, palette, sprite, &mut colours);
			}
			let x = rect.left + at;
			// A later head can use the same sprite with a different
			// nationality. Save its colours while the palette is current.
			if city_screen && let Some(phone) = &mut cx.ui.phone {
				let yields = if status == 0 {
					specialist_yields(cx.gs, city, worker_type)
				} else {
					[0; 5]
				};
				phone.city.population.add(
					cx.es,
					&cx.gs.citizens[citizen],
					sprite,
					x + step / 2,
					yields,
				);
				at += step;
				continue;
			}
			// A head past the art's sprites is none, and draws nothing.
			if let Some(sprite) = sprite {
				draw(
					cx,
					sprite,
					surface,
					x,
					(rect.bottom - rect.top - head) / 2 + rect.top,
				);
			}
			if compact == 0 && status == 0 {
				// A row of each kind's icons, half an icon apart, a quarter of
				// the rectangle's height above its bottom.
				let row = |cx: &mut UiCx<'_>, k: usize, n: i32| {
					let icon = domestic_icon(cx.ui, k);
					for j in 0..n {
						let y = rect.bottom - (rect.bottom - rect.top) / 4;
						let width = cx.es.sprites[icon].width;
						draw(cx, icon, surface, width / 2 * j + x, y);
					}
				};
				let kind = specialist_yields(cx.gs, city, worker_type);
				row(cx, domestic_icon::LUXURY_ICON, kind[0]);
				row(cx, domestic_icon::SCIENCE_ICON, kind[1]);
				row(cx, domestic_icon::TAX_ICON, kind[2]);
				row(cx, domestic_icon::CONSTRUCTION_ICON, kind[3]);
				row(cx, domestic_icon::CORRUPTION_ICON, kind[4]);
			}
			at += step;
		}
		if any {
			at += step;
		}
	}
}

// Civil engineers contribute shields only to an improvement. As in
// the city screen, a kind past the scenario's records yields nothing.
fn specialist_yields(gs: &GameState, city: CityRef, worker_type: i32) -> [i32; 5] {
	gs.scenario
		.citizens
		.as_ref()
		.and_then(|kinds| kinds.get(worker_type as usize))
		.map_or([0; 5], |k| {
			let production = if gs.cities[city].order.r#type == City::IMPROVEMENT {
				k.construction
			} else {
				0
			};
			[k.luxury, k.research, k.tax, production, k.corruption]
		})
}

/// The index of the citizen whose head `city_draw_population` draws at
/// (x, y) in `rect` (0x004bec50), or -1 for none: outside `rect`, past the
/// heads, or in a gap between the moods' groups.
pub fn city_citizen_id(cx: &mut UiCx<'_>, city: CityRef, x: i32, y: i32, rect: &mut UiRect) -> i32 {
	if x < rect.left || rect.right < x || rect.bottom < y || y < rect.top {
		return -1;
	}
	let gs: &GameState = cx.gs;
	let heads = gs.cities[city].population.size + 4;
	let step = squeezed(heads, CITIZEN_HEAD_WIDTH, rect.right - rect.left);
	let mut column = (x - rect.left) / step;
	if !(0..heads).contains(&column) {
		return -1;
	}
	// The heads to the column, counting a gap after each mood's group.
	for mood in Citizen::HAPPY..=Citizen::SPECIALIST {
		let mut any = false;
		for k in 0..=gs.cities[city].citizens.last {
			let Some(citizen) = citizen_in(gs, city, k) else {
				continue;
			};
			let z = &gs.citizens[citizen];
			if z.mood != mood {
				continue;
			}
			any = true;
			if column == 0 {
				return z.index;
			}
			column -= 1;
		}
		if any {
			column -= 1;
		}
	}
	-1
}

/// The shields' icons (0x004bfab0): a wasted shield for each the city
/// wastes, then two icons' gap and a shield for each it keeps, eight pixels
/// down `rect`, squeezed together where they would overflow it; where they
/// fit, the kept ones end at its right.
pub fn city_draw_production_income_icons(
	cx: &mut UiCx<'_>,
	city: CityRef,
	surface: Option<SurfaceAt>,
	rect: &mut UiRect,
) {
	let shield = domestic_icon(cx.ui, domestic_icon::SHIELD_ICON);
	let wasted = domestic_icon(cx.ui, domestic_icon::WASTED_SHIELD_ICON);
	let waste = |gs: &GameState| gs.cities[city].yields[City::SHIELD_WASTE as usize];
	let kept = |gs: &GameState| gs.cities[city].yields[City::SHIELDS_NET as usize];
	let shield_width = cx.es.sprites[shield].width;
	let step = squeezed(
		waste(cx.gs) + kept(cx.gs) + 2,
		shield_width,
		rect.right - rect.left,
	);
	let y = rect.top + 8;
	let (waste, kept) = (waste(cx.gs), kept(cx.gs));
	let mut at = 0;
	for k in 0..waste + kept {
		if k < waste {
			draw(cx, wasted, surface, rect.left + at, y);
		} else {
			// Where nothing is squeezed, the kept shields end at the right.
			if k == waste && step == cx.es.sprites[shield].width {
				at = rect.right - (kept + 2) * step - rect.left;
			}
			draw(cx, shield, surface, rect.left + 2 * step + at, y);
		}
		at += step;
	}
}

/// The units on the city's tile (0x004c0750), each its icon in the city
/// owner's colours 0x20 pixels after the last, from the left of `rect`: the
/// first `skip` of them only counted, and those past `rect`'s width counted
/// but not drawn, each into `*more` and the result. Each land unit with an
/// attack or a defence, up to the government's military police limit, has
/// a happy face over its icon. With `compact` 1 (the military advisor's)
/// the leaders are left out and the icons centred on `rect`'s height, else
/// each has its health bar beside it. `*drawn_at` (where given) is where
/// the next icon would go.
#[allow(clippy::too_many_arguments)]
pub fn city_draw_garrisoned_units(
	cx: &mut UiCx<'_>,
	city: CityRef,
	surface: Option<SurfaceAt>,
	rect: &mut UiRect,
	skip: i32,
	mut drawn_at: Option<&mut i32>,
	compact: i32,
	more: &mut i32,
) -> bool {
	// The walk's next unit and the colours of an icon's palette, where the
	// original's frame has them.
	let mut next = 0;
	let mut colours = [0u8; 0x300];
	// The military advisor's font (military::get_font, whose answer is
	// unread) and its gold style (military::style_gold), as the header
	// inlines them.
	font_get(cx, 8, 0);
	if let Some(at) = surface {
		with_surface_mut(cx, at, |s| s.set_text_color(0x800014d2, !0, 2, 2));
	}
	let mut any_more = false;
	let (mut police, mut count, mut at) = (0, 0, 0);
	let owner = u32::from(cx.gs.cities[city].owner);
	let government = player(cx.gs, owner).government;
	let limit =
		scenario::record(cx.gs.scenario.governments.as_deref(), government).military_police_limit;
	let (x, y) = {
		let city_data = &cx.gs.cities[city];
		(i32::from(city_data.x), i32::from(city_data.y))
	};
	if cx.gs.scenario.map.in_bounds(x, y) {
		let tile = civ3_game::state::map::tile_at(cx.gs, x, y);
		let mut id = Stack { next: &mut next }.first(cx.gs, tile);
		while id != -1 {
			let unit = cx
				.gs
				.unit_list
				.object(id)
				.filter(|&unit| compact != 1 || !Unit::is_leader(cx.gs, unit));
			if let Some(unit) = unit {
				let (r#type, unit_owner, leader_kind) = {
					let unit_data = &cx.gs.units[unit];
					(unit_data.r#type, unit_data.owner, unit_data.leader_kind)
				};
				let index = icon_index(&mut cx.rules(), r#type, unit_owner, leader_kind as u32);
				let icon = cx
					.ui
					.unit_icons
					.as_ref()
					.expect("the units' icons, which the art loads")[index as u32 as usize];
				let class = scenario::unit_type(cx.gs, r#type).unit_class;
				let polices = class == UnitPrototype::LAND
					&& (Unit::attack_strength(cx.gs, unit) > 0
						|| Unit::defence_strength(cx.gs, unit) > 0)
					&& police < limit;
				if polices {
					police += 1;
				}
				if count < skip {
					any_more = true;
					*more += 1;
				} else if at + 0x20 > rect.right - rect.left {
					*more += 1;
					if let Some(drawn_at) = drawn_at.as_deref_mut() {
						*drawn_at = -1;
					}
					any_more = true;
				} else {
					let left = rect.left + at;
					let top = rect.top
						+ if compact != 0 {
							(rect.bottom - cx.es.sprites[icon].height - rect.top) / 2
						} else {
							0
						};
					if polices {
						let happy = domestic_icon(cx.ui, domestic_icon::HAPPY_ICON);
						draw(cx, happy, surface, left + 10, top - 10);
					}
					let palette = player_palette(cx, player(cx.gs, owner).colour);
					recolour_icon(cx, palette, Some(icon), &mut colours);
					draw(cx, icon, surface, left, top);
					if compact == 0
						&& let Some(at) = surface
					{
						unit_draw_health_bar(cx, unit, at, left - 6, top, false);
					}
					cx.es.temp_str[0] = 0;
					at += 0x20;
				}
				count += 1;
			}
			id = Stack { next: &mut next }.after(cx.gs);
		}
	}
	if let Some(drawn_at) = drawn_at {
		*drawn_at = at;
	}
	any_more
}

/// `f` on the surface at `at`.
fn with_surface_mut<T>(cx: &mut UiCx<'_>, at: SurfaceAt, f: impl FnOnce(&mut Buffer) -> T) -> T {
	cx.with_surface(at, |_, s| f(s))
}

/// The city's HUD icons, drawn on `surface` at (x, y), each kept with where
/// it is: for the screen's player's city its intelligence agency's (as
/// shows_espionage_icons's), and for its capital the capital's and, where its
/// espionage of kind 1 can act, the embassy's; for another's capital, the
/// spy's where the screen's player has one there, the capital's, and the
/// embassy's where it has one and is at peace with the owner.
pub fn draw_espionage_icons(
	cx: &mut UiCx<'_>,
	city: CityRef,
	surface: Option<SurfaceAt>,
	x: i32,
	y: i32,
) {
	const SPY_ICON: i32 = 0;
	const CAPITAL_ICON: i32 = 1;
	const EMBASSY_ICON: i32 = 2;
	{
		let city_data = &mut cx.gs.cities[city];
		city_data.hud_icons = [-1; 9];
		city_data.hud_drawn = 0;
	}
	let mut icons = Vec::with_capacity(3);
	let owner = i32::from(cx.gs.cities[city].owner);
	let screen = cx
		.ui
		.windows
		.part::<Console>(cx.ui.console.id)
		.screen_player;
	let capital = |gs: &GameState| gs.cities[city].id == player(gs, owner as u32).capital;
	if owner == screen {
		if Leader::count_wonders_with_small_flag(
			cx.gs,
			owner,
			Building::ALLOWS_SPY_MISSIONS,
			Some(city),
		) > 0
			&& Espionage::is_available(cx.gs, owner, 1) != 0
		{
			icons.push(SPY_ICON);
		}
		if capital(cx.gs) {
			icons.push(CAPITAL_ICON);
			if Espionage::is_available(cx.gs, owner, 0) != 0 {
				icons.push(EMBASSY_ICON);
			}
		}
	} else if capital(cx.gs) {
		let viewer = player(cx.gs, screen as u32);
		let (spy, embassy, at_war) = (
			viewer.spy[owner as usize],
			viewer.embassy[owner as usize],
			viewer.at_war[owner as usize],
		);
		if spy != 0 {
			icons.push(SPY_ICON);
		}
		icons.push(CAPITAL_ICON);
		if embassy != 0 && at_war == 0 {
			icons.push(EMBASSY_ICON);
		}
	}
	for (i, icon) in icons.into_iter().enumerate() {
		// Hiding city names must still update the game's icon records.
		if let Some(surface) = surface {
			let sprite = cx.ui.espionage_icons[icon as usize];
			draw(cx, sprite, Some(surface), x, y);
		}
		let city_data = &mut cx.gs.cities[city];
		city_data.hud_icons[3 * i] = icon;
		city_data.hud_icons[3 * i + 1] = x;
		city_data.hud_icons[3 * i + 2] = y;
		city_data.hud_drawn = 1;
	}
}

/// The kind of the first icon `draw_espionage_icons` drew whose square holds (x,
/// y), the spy's or the embassy's (not the capital's), or -1. The squares
/// are 25 pixels and edges, a constant of .rdata (0x0066d518).
pub fn clicked_on_espionage_icon(gs: &GameState, city: CityRef, x: i32, y: i32) -> i32 {
	const SIZE: i32 = 25;
	const CAPITAL_ICON: i32 = 1;
	gs.cities[city]
		.hud_icons
		.chunks(3)
		.find(|icon| {
			let (kind, left, top) = (icon[0], icon[1], icon[2]);
			kind > -1
				&& kind != CAPITAL_ICON
				&& (left..=left + SIZE).contains(&x)
				&& (top..=top + SIZE).contains(&y)
		})
		.map_or(-1, |icon| icon[0])
}

/// Its picture on `surface` (0x004bfbf0), centred on (x, y), of its era,
/// culture group and level: 0 to 2 by its size against the scenario's
/// sizes, a level higher for its owner's capital (at most 2), and 3 for a
/// level 0 city with a defence against bombards but no size level; the
/// sprite drawn scaled by `shift` with its two flags. The fourth argument
/// is not read.
#[allow(clippy::too_many_arguments)]
pub fn draw_framed(
	cx: &mut UiCx<'_>,
	city: CityRef,
	surface: SurfaceAt,
	x: i32,
	y: i32,
	a5: u32,
	a6: u32,
	shift: i32,
) {
	let sizes = cx.gs.scenario.rules.city_level_max_size;
	let size = cx.gs.cities[city].population.size;
	let mut level = if size > sizes[1] {
		2
	} else {
		i32::from(size > sizes[0])
	};
	let owner = u32::from(cx.gs.cities[city].owner);
	if cx.gs.cities[city].id == player(cx.gs, owner).capital {
		level = (level + 1).min(2);
	}
	if level == 0 && City::size_level(cx.gs, city) <= 0 && City::bombard_defence(cx.gs, city) > 0 {
		level = 3;
	}
	let (race, era) = {
		let leader = player(cx.gs, owner);
		(leader.race, leader.era)
	};
	let group = scenario::civilization(cx.gs, race).culture_group;
	let sprite = cx.ui.city_sprites[((era + level * 4) * 5 + group) as usize];
	let width_shift = shift as u32 & 31;
	let (w, h) = {
		let s = &cx.es.sprites[sprite];
		(s.width, s.height)
	};
	let mut s = std::mem::take(&mut cx.es.sprites[sprite]);
	with_dest(cx, Some(surface), |calls, dest| {
		s.draw_scaled(
			calls,
			dest,
			(x - (w >> width_shift)) as u32,
			(y - (h >> width_shift)) as u32,
			a5,
			a6,
			shift as u32,
			None,
		);
	});
	cx.es.sprites[sprite] = s;
}

#[cfg(test)]
mod tests;
