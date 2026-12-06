//! The demographics screen (`crate::advisor_demographics`).
//!
//! The statistics' floats are the original's x87 at Windows' 53 bits: a
//! double reckoned and stored as a float, each comparison with the double
//! unrounded.

use civ3_base::F32;
use civ3_base::x86::{bit, divide_error, ftol};
use civ3_engine::files::TextReader;
use civ3_engine::flc::{Sprite, SpriteRef};
use civ3_engine::pcx::{Surface, SurfaceOwner};
use civ3_engine::regions::{UiRect, WindowId};
use civ3_engine::text::text_helpers::text_spread;
use civ3_game::city::{City, CityRef};
use civ3_game::player::Player;
use civ3_game::scenario::Scenario;
use civ3_game::state::{GameState, scenario};

use crate::advisor_demographics::Demographics;
use crate::advisors::advisor_base::{screen_player, set_class, sound};
use crate::art::interface_art::line_or_empty;
use crate::civilopedia::Civilopedia;
use crate::controls::Button;
use crate::controls::button_input::draw_sprite;
use crate::controls::context_menu_items::window_dismiss;
use crate::controls::ui_styles::font_get;
use crate::controls::window::window_open;
use crate::dispatch;
use crate::engine::form::{Form, SurfaceAt, Window};
use crate::engine::text::text_alignment::SurfaceTextAlignment;
use crate::engine::text::text_flow::SurfaceTextFlow;
use crate::engine::text::text_markup::SurfaceTextMarkup;
use crate::engine::window::window_helpers::jgl_surface_of;
use crate::popup::popup_reset::close_popups;
use crate::state::UiCx;

mod source_literals {
	civ3_base::string!(pub str_art_demographics = b"art\\advisors\\demographics.pcx");
	civ3_base::string!(pub str_demo_win = b"DEMO_WIN");
}
use source_literals::*;

type D = Demographics;
type PerPlayerF = [f32; 32];
type PerPlayerI = [i32; 32];

/// "Exit"
const label_exit: u32 = 0x6f0;

/// A building's part in literacy and life expectancy.
const a_third: f64 = f64::from_bits(0x3fd5_5555_5555_5555);

/// Each city of the game, in the list's order.
fn each_city(gs: &mut GameState, mut f: impl FnMut(&mut GameState, CityRef)) {
	let mut id = 0;
	while id <= gs.city_list.last {
		if let Some(city) = gs.city_list.object(id) {
			f(gs, city);
		}
		id += 1;
	}
}

/// The others ranked with the screen's player: in the game, past the
/// barbarians.
fn ranked(gs: &GameState, mine: i32, p: i32) -> bool {
	let id = gs.players[p as usize].id as u32;
	gs.game.player_bits & bit(id as i32) != 0 && p != mine && id != 0
}

/// The rank: one more for each other for whom `better(p)` holds.
fn rank_where(gs: &GameState, mine: i32, better: impl Fn(usize) -> bool) -> i32 {
	let mut rank = 1;
	for p in 0..32 {
		if ranked(gs, mine, p) && better(p as usize) {
			rank += 1;
		}
	}
	rank
}

/// Each tile that a player holds, with that player.
fn each_held_tile(gs: &GameState, mut f: impl FnMut(&civ3_game::map::Tile)) {
	let map = &gs.scenario.map;
	for i in 0..i32::from(map.tile_count) {
		let tile = &gs.tiles[map.tile(gs, i)];
		if tile.get_territory() != 0 {
			f(tile);
		}
	}
}

/// Plain double compares: false for NaN, matching the original's fcom
/// checks.
fn at_most_99(v: f32) -> f64 {
	if f64::from(v) < 99.0 {
		f64::from(v)
	} else {
		99.0
	}
}

fn owner(gs: &GameState, city: CityRef) -> usize {
	usize::from(gs.cities[city].owner)
}

fn size(gs: &GameState, city: CityRef) -> i32 {
	gs.cities[city].population.size
}

fn in_game(gs: &GameState, p: usize) -> bool {
	gs.game.player_bits & bit(gs.players[p].id) != 0
}

impl Demographics {
	/// Its constructor: its form's and its button's, then its vtables.
	pub fn construct(cx: &mut UiCx<'_>, id: WindowId) {
		Form::construct(cx, id);
		set_class(
			cx,
			id,
			civ3_base::vtable!(demographics_vtable),
			civ3_base::vtable!(demographics_part_vtable),
		);
		let exit = screen(cx, id).exit.id;
		Button::construct(cx, exit);
	}

	/// Its destructor: its vtables, its button's, then its form's.
	pub fn destruct(cx: &mut UiCx<'_>, id: WindowId) {
		set_class(
			cx,
			id,
			civ3_base::vtable!(demographics_vtable),
			civ3_base::vtable!(demographics_part_vtable),
		);
		let exit = screen(cx, id).exit.id;
		Button::destruct(cx, exit);
		Form::destruct(cx, id);
	}

	pub fn approval(gs: &mut GameState, mine: i32, rank: &mut i32) -> f64 {
		let mut rate: PerPlayerF = [0.0; 32];
		let mut citizens: PerPlayerI = [0; 32];
		each_city(gs, |gs, city| {
			let size = size(gs, city);
			let owner = owner(gs, city);
			citizens[owner] += size;
			let idle = City::citizens_in_mood(gs, city, 2);
			let content = City::citizens_in_mood(gs, city, 0);
			let r = &mut rate[owner];
			*r = (f64::from(size - idle + content) + f64::from(*r)) as f32;
		});
		let m = mine as usize;
		let own = (f64::from(rate[m]) * 50.0 / f64::from(citizens[m].max(1))) as f32;
		*rank = rank_where(gs, mine, |p| {
			f64::from(rate[p]) * 50.0 / f64::from(citizens[p]) > f64::from(own)
		});
		f64::from(own)
	}

	pub fn population(gs: &mut GameState, mine: i32, rank: &mut i32) -> f64 {
		let mut people: PerPlayerF = [0.0; 32];
		each_city(gs, |gs, city| {
			let size = f64::from(size(gs, city) as f32);
			let owner = owner(gs, city);
			let factor = Player::food_cost_factor(gs, owner as i32, false) as u32 as i32;
			if factor == 0 {
				divide_error("Demographics::population");
			}
			let stored = (gs.cities[city].food as u32).wrapping_mul(10000) as i32 / factor;
			let v = &mut people[owner];
			*v = (f64::from(stored) + (size + 1.0) * size * 0.5 * 10000.0 + f64::from(*v)) as f32;
		});
		let own = people[mine as usize];
		*rank = rank_where(gs, mine, |p| people[p] > own);
		f64::from(own)
	}

	pub fn gnp(gs: &mut GameState, mine: i32, rank: &mut i32) -> f64 {
		let mut gnp: PerPlayerF = [0.0; 32];
		for p in 0..32 {
			if in_game(gs, p) {
				gnp[p] = Player::gnp(gs, p as i32) as f32;
			}
		}
		let own = gnp[mine as usize];
		*rank = rank_where(gs, mine, |p| gnp[p] > own);
		f64::from(own)
	}

	pub fn goods(gs: &mut GameState, mine: i32, rank: &mut i32) -> f64 {
		let mut goods: PerPlayerF = [0.0; 32];
		each_city(gs, |gs, city| {
			let owner = owner(gs, city);
			let v = &mut goods[owner];
			*v = (f64::from(gs.cities[city].yields[City::shields_net as usize]) + f64::from(*v))
				as f32;
		});
		let own = goods[mine as usize];
		*rank = rank_where(gs, mine, |p| goods[p] > own);
		f64::from(own)
	}

	pub fn land(gs: &mut GameState, mine: i32, rank: &mut i32) -> f64 {
		let mut tiles: PerPlayerI = [0; 32];
		each_held_tile(gs, |tile| tiles[usize::from(tile.get_territory())] += 1);
		let own = tiles[mine as usize];
		*rank = rank_where(gs, mine, |p| tiles[p] > own);
		f64::from((own as u32).wrapping_mul(100) as i32)
	}

	pub fn literacy(gs: &mut GameState, mine: i32, rank: &mut i32) -> f64 {
		let mut has_university = [0u8; 32];
		let mut checked = [0u8; 32];
		let mut people: PerPlayerI = [0; 32];
		let mut literate: PerPlayerF = [0.0; 32];
		each_city(gs, |gs, city| {
			let owner = owner(gs, city);
			let size = size(gs, city);
			people[owner] += size;
			for b in 0..gs.scenario.building_count {
				let rec = scenario::building(gs, b);
				let (characteristics, required_tech) = (rec.characteristics, rec.required_tech);
				if characteristics & 0x20 == 0 {
					continue;
				}
				if City::has_improvement(gs, city, b, true)
					&& !City::improvement_obsolete(gs, city, b)
				{
					let part = if characteristics & 4 != 0 {
						1.0
					} else if characteristics & 8 != 0 {
						0.5
					} else {
						a_third
					};
					literate[owner] = (f64::from(size) * part + f64::from(literate[owner])) as f32;
				}
				if checked[owner] == 0
					&& characteristics & 4 != 0
					&& Player::has_tech(gs, owner as i32, required_tech)
				{
					has_university[owner] = 1;
					checked[owner] = 1;
				}
			}
		});
		for p in 0..32 {
			if has_university[p] != 0 {
				literate[p] = (f64::from(people[p]) * 3.0 * 0.01 + f64::from(literate[p])) as f32;
			}
		}
		let m = mine as usize;
		let rate = (f64::from(literate[m]) / f64::from(people[m].max(1))) as f32;
		let own = (f64::from(rate) * 100.0) as f32;
		*rank = rank_where(gs, mine, |p| {
			f64::from(literate[p]) / f64::from(people[p].max(1)) * 100.0 > f64::from(own)
		});
		at_most_99(own)
	}

	pub fn disease(gs: &mut GameState, mine: i32, rank: &mut i32) -> f64 {
		let mut tiles: PerPlayerI = [0; 32];
		let mut sick: PerPlayerF = [0.0; 32];
		each_held_tile(gs, |tile| {
			let held = usize::from(tile.get_territory());
			tiles[held] += 1;
			// The jungle's and the marsh's [guess].
			if tile.terrain_type() == 8 || tile.terrain_type() == 4 {
				let v = &mut sick[usize::from(tile.get_territory())];
				*v = (f64::from(*v) + 1.0) as f32;
			}
		});
		let share = |p: usize| f64::from(sick[p]) * 100.0 / f64::from(tiles[p].max(1));
		let own = share(mine as usize) as f32;
		*rank = rank_where(gs, mine, |p| share(p) < f64::from(own));
		f64::from(own)
	}

	pub fn pollution(gs: &mut GameState, mine: i32, rank: &mut i32) -> f64 {
		let mut dirty: PerPlayerF = [0.0; 32];
		each_held_tile(gs, |tile| {
			if tile.has_pollution(0) == 0 {
				return;
			}
			let v = &mut dirty[usize::from(tile.get_territory())];
			*v = (f64::from(*v) + 1.0) as f32;
		});
		let own = dirty[mine as usize];
		*rank = rank_where(gs, mine, |p| dirty[p] < own);
		f64::from(own)
	}

	pub fn life_expectancy(gs: &mut GameState, mine: i32, rank: &mut i32) -> f64 {
		let mut people: PerPlayerF = [0.0; 32];
		let mut helped: PerPlayerF = [0.0; 32];
		each_city(gs, |gs, city| {
			let owner = owner(gs, city);
			let size = size(gs, city);
			let add = |v: &mut f32, part: f64| *v = (f64::from(size) * part + f64::from(*v)) as f32;
			add(&mut people[owner], 1.0);
			for b in 0..gs.scenario.building_count {
				if !City::has_improvement(gs, city, b, true)
					|| City::improvement_obsolete(gs, city, b)
				{
					continue;
				}
				let rec = scenario::building(gs, b);
				if rec.flags & 0x200 != 0 {
					add(&mut helped[owner], a_third);
				}
				if rec.wonder_flags & 0x200 != 0 {
					add(&mut helped[owner], 1.0);
				}
				if rec.flags & 0x800 != 0 {
					add(&mut helped[owner], a_third);
				}
				if rec.flags & 0x1000 != 0 {
					add(&mut helped[owner], a_third);
				}
			}
		});
		let people_of = |p: usize| {
			if f64::from(people[p]) < 1.0 {
				1.0
			} else {
				f64::from(people[p])
			}
		};
		let m = mine as usize;
		let own = (f64::from(helped[m]) / people_of(m) * 80.0 + 20.0) as f32;
		*rank = rank_where(gs, mine, |p| {
			80.0 / people_of(p) * f64::from(helped[p]) + 20.0 > f64::from(own)
		});
		at_most_99(own)
	}

	pub fn family_size(gs: &mut GameState, mine: i32, rank: &mut i32) -> f64 {
		let mut children: PerPlayerF = [0.0; 32];
		let mut cities: PerPlayerI = [0; 32];
		each_city(gs, |gs, city| {
			let owner = owner(gs, city);
			cities[owner] += 1;
			let half = f64::from(gs.cities[city].yields[City::food_surplus as usize]) * 0.5;
			let v = &mut children[owner];
			*v = (f64::from(*v) + if half > 1.0 { half } else { 1.0 }) as f32;
		});
		let mean = |p: usize| f64::from(children[p]) / f64::from(cities[p]);
		let own = mean(mine as usize) as f32;
		*rank = rank_where(gs, mine, |p| mean(p) > f64::from(own));
		f64::from(own)
	}

	pub fn military(gs: &mut GameState, mine: i32, rank: &mut i32) -> f64 {
		let mut units: PerPlayerF = [0.0; 32];
		let mut people: PerPlayerI = [0; 32];
		for p in 0..32 {
			if in_game(gs, p) {
				units[p] = gs.players[p].military_unit_count as f32;
			}
		}
		each_city(gs, |gs, city| people[owner(gs, city)] += size(gs, city));
		let per_person = |p: usize| f64::from(units[p]) * 10.0 / f64::from(people[p].max(1));
		let own = per_person(mine as usize) as f32;
		*rank = rank_where(gs, mine, |p| per_person(p) > f64::from(own));
		f64::from(own)
	}

	pub fn income(gs: &mut GameState, mine: i32, rank: &mut i32) -> f64 {
		let mut income: PerPlayerF = [0.0; 32];
		let mut people: PerPlayerI = [0; 32];
		each_city(gs, |gs, city| {
			let owner = owner(gs, city);
			let size = size(gs, city);
			let goods = gs.scenario.resource_count;
			if goods > 0 {
				let mut sum = f64::from(income[owner]);
				for g in 0..goods {
					if gs.cities[city].resources & bit(g) != 0 {
						sum += f64::from(size);
					}
				}
				income[owner] = sum as f32;
			}
			income[owner] = (f64::from(size) + f64::from(income[owner])) as f32;
			people[owner] += size;
		});
		let per_person = |p: usize| f64::from(income[p]) / f64::from(people[p]);
		let own = per_person(mine as usize) as f32;
		*rank = rank_where(gs, mine, |p| per_person(p) > f64::from(own));
		f64::from(own)
	}

	pub fn productivity(gs: &mut GameState, mine: i32, rank: &mut i32) -> f64 {
		let mut output: PerPlayerI = [0; 32];
		each_city(gs, |gs, city| {
			let yields = &gs.cities[city].yields;
			output[owner(gs, city)] += yields[City::commerce_net as usize]
				+ yields[City::shields_net as usize]
				+ yields[City::food_surplus as usize];
		});
		let own = output[mine as usize];
		*rank = rank_where(gs, mine, |p| output[p] > own);
		f64::from(own)
	}

	/// Its thirteen statistics reckoned, each with its rank.
	pub fn reckon(cx: &mut UiCx<'_>, id: WindowId) {
		let mine = screen_player(cx);
		let statistics: [fn(&mut GameState, i32, &mut i32) -> f64; 13] = [
			D::approval,
			D::population,
			D::gnp,
			D::goods,
			D::land,
			D::literacy,
			D::disease,
			D::pollution,
			D::life_expectancy,
			D::family_size,
			D::military,
			D::income,
			D::productivity,
		];
		for (k, statistic) in statistics.iter().enumerate() {
			let mut rank = screen(cx, id).ranks[k];
			let value = statistic(cx.gs, mine, &mut rank) as f32;
			let screen = screen_mut(cx, id);
			screen.ranks[k] = rank;
			screen.values[k] = F32::new(value);
		}
	}

	/// The statistics' rows: each's name, its value with what goes before
	/// and after it, and its rank, the first in rank standing out. The
	/// colours are RGB555's: the originals ask jgl's IsRGB565 (slot 0xb4)
	/// for each, even for black, which answers 0.
	pub fn draw_statistics(cx: &mut UiCx<'_>, id: WindowId) {
		let surface = SurfaceAt::Form(id);
		let label = |cx: &UiCx<'_>, k: u32| screen(cx, id).labels[k as usize].view().to_vec();
		let plain_font = |cx: &mut UiCx<'_>| {
			let font = font_get(cx, 0xa, 0);
			set_font(cx, id, font);
		};
		let draw_temp = |cx: &mut UiCx<'_>, x: u32, y: u32| {
			let text = cx.es.temp_str.view().to_vec();
			Surface::draw_text_centered_at(cx, surface, &text, x, y, text.len() as i32);
		};
		const names_x: u32 = 0x26c;
		const values_x: u32 = 0x31e;
		const ranks_x: u32 = 0x39a;

		D::reckon(cx, id);
		plain_font(cx);
		cx.es.temp_str.data_mut()[0] = 0;
		let text = label(cx, D::rank);
		cx.es.temp_str.append(&text);
		style(cx, id, 0x80007c00);
		draw_temp(cx, ranks_x, 0x6e);
		plain_font(cx);

		// What each row's value has before it and after it.
		struct Row {
			dollars: bool,
			space_after_dollars: bool,
			unit: u32,
		}
		const fn row(dollars: bool, space_after_dollars: bool, unit: u32) -> Row {
			Row {
				dollars,
				space_after_dollars,
				unit,
			}
		}
		const rows: [Row; D::statistic_count as usize] = [
			row(false, false, D::percent),
			row(false, false, 0),
			row(true, false, D::million),
			row(false, false, D::megatons),
			row(false, false, D::square_miles),
			row(false, false, D::percent),
			row(false, false, D::percent),
			row(false, false, D::tons),
			row(false, false, D::years),
			row(false, false, D::children),
			row(false, false, D::years),
			row(true, true, D::per_capita),
			row(false, false, 0),
		];
		for k in 0..D::statistic_count {
			let y = 0x98 + k * 0x2a;
			// The first in rank stands out.
			let rank = screen(cx, id).ranks[k as usize];
			style(cx, id, if rank == 1 { 0x800001d7 } else { 0x80000000 });
			cx.es.temp_str.data_mut()[0] = 0;
			let text = label(cx, D::statistics + k);
			cx.es.temp_str.append(&text);
			draw_temp(cx, names_x, y);
			if rank == -1 {
				continue;
			}
			cx.es.temp_str.data_mut()[0] = 0;
			let row = &rows[k as usize];
			if row.dollars {
				let text = label(cx, D::dollars);
				cx.es.temp_str.append(&text);
			}
			if row.space_after_dollars {
				cx.es.temp_str.append(b" ");
			}
			let value = ftol(f64::from(screen(cx, id).values[k as usize].get()));
			cx.es.temp_str.append(value.to_string().as_bytes());
			if row.unit != 0 {
				cx.es.temp_str.append(b" ");
				let text = label(cx, row.unit);
				cx.es.temp_str.append(&text);
			}
			draw_temp(cx, values_x, y);
			cx.es.temp_str.data_mut()[0] = 0;
			cx.es.temp_str.assign(rank.to_string().as_bytes());
			draw_temp(cx, ranks_x, y);
		}
	}

	/// The two headings, spread out, and the exit button made.
	pub fn draw_headings(cx: &mut UiCx<'_>, id: WindowId) {
		let surface = SurfaceAt::Form(id);
		let font = font_get(cx, 0x18, 0);
		set_font(cx, id, font);
		style(cx, id, 0x80000000);
		let heading = |cx: &mut UiCx<'_>, text: Vec<u8>, x: u32| {
			cx.es.temp_str.data_mut()[0] = 0;
			cx.es.temp_str.assign(&text);
			text_spread(cx.es.temp_str.data_mut(), 0x104, 0x20, 2);
			let text = cx.es.temp_str.view().to_vec();
			Surface::draw_text(cx, surface, &text, x, 0x23, text.len() as i32);
		};
		let text = screen(cx, id).labels[D::top_cities as usize]
			.view()
			.to_vec();
		heading(cx, text, 0x7a);
		let text = screen(cx, id).labels[D::title as usize].view().to_vec();
		heading(cx, text, 0x240);
		let exit = screen(cx, id).exit.id;
		Button::create_button(cx, exit, None, 0, 0x3b8, 0x2ce, 0x48, 0x30, Some(id), 0);
		let sprites = cx.ui.advisor_close_sprites;
		for k in 0..3 {
			cx.ui.windows.part_mut::<Button>(exit).images[k] = Some(sprites[k]);
		}
		cx.es.temp_str.data_mut()[0] = 0;
		let text = civ3_game::state::labels::get(cx.gs, cx.es, label_exit)
			.unwrap_or_default()
			.to_vec();
		cx.es.temp_str.assign(&text);
		let tip = cx.es.temp_str.view().to_vec();
		Button::set_tooltip(cx, exit, Some(&tip));
		dispatch::refresh(cx, exit);
	}

	/// The five best cities: each's picture, its name and size in a frame
	/// of its owner's colours, its icon, and its wonders, eight to a row.
	pub fn draw_cities(cx: &mut UiCx<'_>, id: WindowId) {
		let surface = SurfaceAt::Form(id);
		// The rectangle the jgl surface fills and the text is drawn in.
		let mut rect = UiRect::default();
		let font = |cx: &mut UiCx<'_>, size: i32| {
			let font = font_get(cx, size, 0);
			set_font(cx, id, font);
		};
		let fill_rect = |cx: &mut UiCx<'_>, rect: &UiRect, color: u32, alpha: u32| {
			if let Some(jgl) = jgl_surface_of(cx, surface) {
				let (state, mut global) = civ3_engine::graphics::drawing::jgl_and_global(cx.es);
				civ3_jgl::surface::Surface::tint(
					state,
					jgl,
					Some(rect),
					color as i32,
					alpha as i32,
					civ3_engine::graphics::drawing::as_holder(&mut global),
				);
			}
		};
		let text_in_rect = |cx: &mut UiCx<'_>, rect: &mut UiRect| {
			let text = cx.es.temp_str.view().to_vec();
			Surface::draw_text_in_rect(cx, surface, &text, rect, text.len() as i32);
		};
		let line = |cx: &mut UiCx<'_>, x0: i32, y0: i32, x1: i32, y1: i32| {
			cx.es.opengl_renderer.draw_line(x0, y0, x1, y1);
		};
		let owner_color = |cx: &mut UiCx<'_>, city: CityRef| {
			let owner = i32::from(cx.gs.cities[city].owner);
			Player::color(&mut cx.rules(), owner)
		};
		let set_rect = |rect: &mut UiRect, left: i32, top: i32, right: i32, bottom: i32| {
			*rect = UiRect {
				left,
				top,
				right,
				bottom,
			};
		};
		let gl = &mut cx.es.opengl_renderer;
		gl.set_opacity(0xff);
		gl.set_color(0x80000000);
		gl.set_line_width(1);
		for k in 0..5 {
			let y = 0xbc + k * 0x7a;
			let city_id = screen(cx, id).best_cities[k as usize];
			if city_id == -1 {
				continue;
			}
			// The best cities are the game's, ranked as the screen opens.
			let Some(city) = cx.gs.city_list.object(city_id) else {
				continue;
			};
			crate::city::city_draw::draw_framed(cx, city, surface, 0x89, y - 0x23, 0, 1, 1, 1);
			cx.es.temp_str.data_mut()[0] = 0;
			font(cx, 0xa);
			let name = cx.gs.cities[city].name.view().to_vec();
			cx.es.temp_str.assign(&name);
			let text = cx.es.temp_str.view().to_vec();
			let half = Surface::text_width(cx, surface, Some(&text)) as i32 / 2;
			let icon = City::has_hud_icon(&mut cx.rules(), city);
			let left = 0x6d - half;
			let right = if icon { 0x1c } else { 5 } + half + 0x89;
			let bottom = y + 0x15;
			line(cx, left, y, right, y);
			line(cx, left, y, left, bottom);
			line(cx, right, y, right, bottom);
			line(cx, left, bottom, right, bottom);
			let (name_left, name_right) = (0x85 - half, 0x8d + half);
			set_rect(&mut rect, name_left, y, name_right, y + 0xa);
			style(cx, id, 0x80007fff);
			fill_rect(cx, &rect, 0x80000000, 0x32);
			text_in_rect(cx, &mut rect);
			set_rect(&mut rect, name_left, y + 0xa, name_right, y + 0xb);
			let colour = owner_color(cx, city);
			fill_rect(cx, &rect, colour, 0x19);
			set_rect(&mut rect, name_left, y + 0xb, name_right, bottom);
			fill_rect(cx, &rect, 0x800024a5, 0x19);
			set_rect(&mut rect, left, y, name_left, bottom);
			let colour = owner_color(cx, city);
			fill_rect(cx, &rect, colour, 0x19);
			font(cx, 0x10);
			// The size in the colour of the food it has over.
			let surplus = cx.gs.cities[city].yields[City::food_surplus as usize];
			let color = if surplus > 0 {
				0x80007fff
			} else if surplus == 0 {
				0x80007fe0
			} else {
				0x80007c00
			};
			style(cx, id, color);
			cx.es.temp_str.data_mut()[0] = 0;
			let size = cx.gs.cities[city].population.size;
			cx.es.temp_str.assign(size.to_string().as_bytes());
			text_in_rect(cx, &mut rect);
			if icon {
				set_rect(&mut rect, name_right, y, half + 0xa5, bottom);
				let colour = owner_color(cx, city);
				fill_rect(cx, &rect, colour, 0x19);
				crate::city::city_draw::draw_hud_icon(cx, city, surface, half + 0x8f, y + 2);
			}
			// Its wonders, eight to a row.
			let mut wonders = 0;
			for b in 0..cx.gs.scenario.building_count {
				if scenario::building(cx.gs, b).characteristics & 4 == 0
					|| !City::has_improvement(cx.gs, city, b, true)
				{
					continue;
				}
				let pedia = cx.ui.civilopedia.id;
				let entry = Civilopedia::linked_entry(cx.ui, pedia, b, 0xa);
				Civilopedia::draw_entry_icon(
					cx,
					pedia,
					entry,
					wonders % 8 * 0x21 + 0xe6,
					y - 0xbc + wonders / 8 * 0x21 + 0x64,
					id,
				);
				wonders += 1;
			}
		}
	}

	/// `void paint()`, slot 0x58.
	pub fn paint(cx: &mut UiCx<'_>, id: WindowId) {
		let surface = SurfaceAt::Form(id);
		let mut lines = std::mem::take(&mut cx.es.opengl_renderer);
		cx.with_surface(surface, |calls, s| {
			lines.init(SurfaceOwner::es(calls), Some(s));
		});
		cx.es.opengl_renderer = lines;
		// The background, of the screen's showing, which its leaving deletes
		// after its last paint.
		if let Some(background) = live_background(cx, id) {
			draw_sprite(cx, background, surface, 0, 0);
		}
		D::draw_headings(cx, id);
		D::draw_cities(cx, id);
		D::draw_statistics(cx, id);
	}

	/// A key (slot 0x8c): Return and Escape leave with the sound; F1 to F10
	/// leave and leave the key to be sent on; others are kept. Always 1.
	pub fn on_key(cx: &mut UiCx<'_>, id: WindowId, character: i32, key: i32) -> i32 {
		let leave = key == 0xd || key == 0x1b;
		if !leave && !(0x70..=0x79).contains(&key) {
			return 1;
		}
		if leave {
			sound(cx, 0x15);
		}
		delete_background(cx, id);
		dispatch::end_modal(cx, id);
		dispatch::close(cx, id);
		Form::reset_form(cx, id);
		if !leave {
			screen_mut(cx, id).key_after = key;
		}
		1
	}

	/// A button (slot 0xd4): the exit (0) leaves.
	pub fn button(cx: &mut UiCx<'_>, id: WindowId, button: i32) {
		if button != 0 {
			return;
		}
		dispatch::end_modal(cx, id);
		dispatch::close(cx, id);
		Form::reset_form(cx, id);
		delete_background(cx, id);
	}

	/// (0x004fd3f0) The five cities of the most culture of their owner's,
	/// the larger first among equals.
	pub fn rank_cities(cx: &mut UiCx<'_>, id: WindowId) {
		let mut best = [-1i32; 5];
		// Its owner's culture in it.
		let culture = |gs: &GameState, city: CityRef| {
			let c = &gs.cities[city];
			c.culture[usize::from(c.owner)]
		};
		let gs = &*cx.gs;
		let mut city_id = 0;
		while city_id <= gs.city_list.last {
			let at = gs.city_list.object(city_id);
			let this_id = city_id;
			city_id += 1;
			let Some(city) = at else {
				continue;
			};
			for k in 0..5 {
				if best[k] == -1 {
					best[k] = this_id;
					break;
				}
				let other = gs
					.city_list
					.object(best[k])
					.expect("a ranked city is in the list");
				if culture(gs, city) < culture(gs, other)
					|| (culture(gs, city) == culture(gs, other)
						&& gs.cities[city].population.size < gs.cities[other].population.size)
				{
					continue;
				}
				for j in (k + 1..5).rev() {
					best[j] = best[j - 1];
				}
				best[k] = this_id;
				break;
			}
		}
		screen_mut(cx, id).best_cities = best;
	}

	/// (0x004fd030) The screen shown: its labels (#DEMO_WIN) and background
	/// read, its window made in the middle of the screen over the main
	/// screen, its cities ranked, and it run; a key it was left with then
	/// sent on.
	pub fn show(cx: &mut UiCx<'_>, id: WindowId) {
		// The surface and the text reader, where the original's frame has
		// them.
		let mut surface = Surface::new(cx);
		let mut reader = TextReader::new();
		D::show_with(cx, id, &mut surface, &mut reader);
		reader.destruct();
		surface.destruct(cx);
	}

	fn show_with(cx: &mut UiCx<'_>, id: WindowId, surface: &mut Surface, reader: &mut TextReader) {
		let menu = cx.ui.right_click_menu.id;
		if civ3_game::net::multiplayer::is_multiplayer(cx.gs) && Window::shown(cx, menu) != 0 {
			window_dismiss(cx, menu);
		}
		reader.init(0x104);
		let resolve = |cx: &mut UiCx<'_>, name: &[u8]| {
			Scenario::resolve(&mut cx.rules(), name, true).to_vec()
		};
		let labels_file = cx.es.labels_file.get();
		let path = resolve(cx, labels_file);
		if !reader.open(cx.es, Some(&path), Some(str_demo_win.get())) {
			for k in 0..25 {
				let line = line_or_empty(reader.read_line());
				civ3_io::cp1252::copy_bounded(screen_mut(cx, id).labels[k].data_mut(), &line);
			}
		}
		reader.close();
		let background = cx.es.sprites.insert(Sprite::new());
		let shown = screen_mut(cx, id);
		shown.background = Some(background);
		shown.key_after = 0;
		sound(cx, 0x15);
		let art = resolve(cx, str_art_demographics.get());
		surface.read_pcx(cx, &art, None, 0, 0x100, 1);
		let mut sprite = std::mem::take(&mut cx.es.sprites[background]);
		sprite.copy_surface(cx.es, Some(surface), 0, 0, 0x400, 0x300, 1, 1);
		cx.es.sprites[background] = sprite;
		let centred = |screen: i32, size: i32| (screen - size) / 2;
		let (width, height) = (cx.gs.scenario.screen_width, cx.gs.scenario.screen_height);
		let main_screen = cx.ui.main_screen.id;
		Form::create(
			cx,
			id,
			centred(width, 0x400),
			centred(height, 0x300),
			0x400,
			0x300,
			None,
			0x20,
			Some(main_screen),
			None,
			None,
		);
		D::rank_cities(cx, id);
		window_open(cx, id, 0);
		close_popups(cx, false);
		dispatch::run(cx, id, 0, None, None);
		let key = screen(cx, id).key_after;
		if key != 0 {
			civ3_window::post_key_down(key as u32);
			screen_mut(cx, id).key_after = 0;
		}
	}

	/// `void delete_instance(uint32_t)`, slot 0x0: its destructor, its
	/// form's and its button's (0x1f5c), and its storage freed for flag 1.
	pub fn delete_instance(cx: &mut UiCx<'_>, id: WindowId, flags: u32) {
		D::destruct(cx, id);
		if flags & 1 != 0 {
			cx.ui.windows.free(cx.es, id);
		}
	}

	/// `void delete_owned(uint32_t)`: the same from its surface's vtable.
	pub fn delete_owned(cx: &mut UiCx<'_>, id: WindowId, flags: u32) {
		D::delete_instance(cx, id, flags);
	}
}

fn screen<'a>(cx: &'a UiCx<'_>, id: WindowId) -> &'a Demographics {
	cx.ui.windows.part::<Demographics>(id)
}

fn screen_mut<'a>(cx: &'a mut UiCx<'_>, id: WindowId) -> &'a mut Demographics {
	cx.ui.windows.part_mut::<Demographics>(id)
}

fn style(cx: &mut UiCx<'_>, id: WindowId, colour: u32) {
	cx.ui
		.windows
		.part_mut::<Form>(id)
		.surface
		.set_style0(colour, !0u32, 2, 2);
}

fn set_font(cx: &mut UiCx<'_>, id: WindowId, font: Option<civ3_engine::drawing::DrawingFontRef>) {
	cx.ui
		.windows
		.part_mut::<Form>(id)
		.surface
		.set_font(cx.es, font, None, None, None);
}

/// The background where it is still there: its leaving deletes it and
/// keeps the pointer, which only the next showing replaces.
fn live_background(cx: &UiCx<'_>, id: WindowId) -> Option<SpriteRef> {
	screen(cx, id)
		.background
		.filter(|&sprite| cx.es.sprites.contains(sprite))
}

/// The background deleted, where it is still there; the screen keeps its
/// pointer, as the original's does.
fn delete_background(cx: &mut UiCx<'_>, id: WindowId) {
	if let Some(background) = live_background(cx, id) {
		let mut sprite = std::mem::take(&mut cx.es.sprites[background]);
		sprite.destruct(cx.es);
		cx.es.sprites.remove(background);
	}
}

#[cfg(test)]
mod tests {
	use super::*;

	#[test]
	fn a_third_is_the_originals() {
		assert_eq!(a_third, 1.0 / 3.0);
	}
}
