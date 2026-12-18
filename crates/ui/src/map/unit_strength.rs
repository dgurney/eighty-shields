//! The marks drawn beside a unit on the map: its strength bar, its moves'
//! light and the lines of the units stacked with it.

use civ3_engine::pcx::{BufferOwner, Clip};
use civ3_game::biq::unit_type::UnitPrototype;
use civ3_game::game::{Game, clamp_int};
use civ3_game::state::find_unit;
use civ3_game::unit::{Unit, UnitRef};

use crate::engine::form::SurfaceAt;
use crate::main_screen::Console;
use crate::map::map_renderer::with_engine_sprite;
use crate::state::UiCx;

/// The colours are RGB555's: the original asks `JGLSys::screen_mask`, which
/// answers 0 (jgl's surface format). The top bit makes each a colour, not a
/// palette index.
const BLACK: u32 = 0x8000_0000;
const GREEN: u32 = 0x8000_03e0;
const YELLOW: u32 = 0x8000_7fe0;
const RED: u32 = 0x8000_7c00;
const WHITE: u32 = 0x8000_7fff;

/// The type the original shifts its marks left for, by its Civilopedia
/// entry, outside the scenario setup kind 2.
const SHIFTED_TYPE: &[u8] = b"PRTO_Mech_Infantry";

/// The light of the moves left (0x005ba670), for a unit of the screen's
/// player only, drawn at (x, y): the third of movement_led_sprites for none
/// left where its move is not being animated, the second for some, and the
/// first for all of them.
pub fn unit_draw_moves_led(cx: &mut UiCx<'_>, unit: UnitRef, surface: SurfaceAt, x: i32, y: i32) {
	let mine = |cx: &UiCx<'_>| {
		cx.gs.units[unit].owner
			== cx
				.ui
				.windows
				.part::<Console>(cx.ui.console.id)
				.screen_player
	};
	let led = |cx: &mut UiCx<'_>, k: usize| {
		let sprite = cx.ui.movement_led_sprites[k];
		with_engine_sprite(cx, sprite, surface, |calls, sprite, s| {
			sprite.draw(calls, Some(s), x as u32, y as u32, None);
		});
	};
	if !mine(cx) {
		return;
	}
	let left = |cx: &UiCx<'_>| {
		let used = cx.gs.units[unit].moves_used;
		(Unit::max_move_points(cx.gs, unit) as u32 - used as u32) as i32
	};
	if left(cx) <= 0 && cx.gs.units[unit].moving == 0 {
		led(cx, 2);
	} else if clamp_int(left(cx), 0, 9999) != Unit::max_move_points(cx.gs, unit) {
		led(cx, 1);
	} else {
		led(cx, 0);
	}
}

/// The unit's marks at (x, y) on `surface` (0x005ba750), but for a unit in
/// an army: for a unit with strength, its bar in black, its hit points
/// left in steps of its colour (green while a third or less of them is
/// lost, then yellow, then red, and red with one left), framed in white for
/// a fortified land unit off the water with moves left (or in an army whose
/// bonus of fortification is above 0), where the scenario's bonus is; the
/// light of its moves above the bar; and with `stack`, a line for each unit
/// stacked with it that the screen shows, up to eight, where there are two
/// or more.
pub fn unit_draw_health_bar(
	cx: &mut UiCx<'_>,
	unit_ref: UnitRef,
	surface: SurfaceAt,
	mut x: i32,
	y: i32,
	stack: bool,
) {
	let army = |cx: &UiCx<'_>| {
		let container = cx.gs.units[unit_ref].container;
		find_unit(cx.gs, container)
			.filter(|&a| Unit::has_ability(cx.gs, a, UnitPrototype::ARMY as i32))
	};
	if army(cx).is_some() {
		return;
	}
	let r#type = cx.gs.units[unit_ref].r#type;
	let entry = civ3_game::state::scenario::unit_type(cx.gs, r#type).civilopedia_entry;
	if !Game::is_mod(cx.gs, 2) && entry.view() == SHIFTED_TYPE {
		x -= 4;
	}
	let most = Unit::max_hit_points(cx.gs, unit_ref);
	let hp_left = clamp_int(
		(Unit::max_hit_points(cx.gs, unit_ref) as u32 - cx.gs.units[unit_ref].damage as u32) as i32,
		0,
		9999,
	);
	let per = if 5 * most - 1 > 0x28 {
		(0x29 / most).max(2)
	} else {
		5
	};
	let height = (per * most - 1).min(0x28);
	let top = y - height + 0x18;
	let bar = Clip {
		left: x + 6,
		top,
		right: x + 8,
		bottom: top + height,
	};
	let fill_rect = |cx: &mut UiCx<'_>, rect: &Clip, colour: u32| {
		cx.with_surface(surface, |calls, s| {
			s.fill_rect(calls.es(), Some(rect), colour);
		});
	};
	if Unit::attack_strength(cx.gs, unit_ref) > 0 || Unit::defence_strength(cx.gs, unit_ref) > 0 {
		fill_rect(cx, &bar, BLACK);
		let mut step = bar;
		let damage = cx.gs.units[unit_ref].damage;
		let fill = if most - damage <= 1 {
			RED
		} else if 3 * damage < most || damage == 0 {
			GREEN
		} else if 3 * damage < 2 * most {
			YELLOW
		} else {
			RED
		};
		for _ in 0..hp_left.min(0x14) {
			step.top = step.bottom - per + 1;
			fill_rect(cx, &step, fill);
			step.bottom -= per;
		}
		// Fortified: in an army whose bonus is above 0, or a land unit off the
		// water with moves left where the scenario's bonus is.
		let fortified_land = |cx: &UiCx<'_>| {
			let unit = &cx.gs.units[unit_ref];
			let t = civ3_game::state::map::tile_at(cx.gs, unit.x, unit.y);
			!cx.gs.tiles[t].is_water()
				&& unit.orders == Unit::FORTIFIED
				&& Unit::moves_left(cx.gs, unit_ref) > 0
		};
		let bonus = if let Some(a) = army(cx) {
			Unit::fortification_bonus(cx.gs, a)
		} else if civ3_game::state::scenario::unit_type(cx.gs, r#type).unit_class
			== UnitPrototype::LAND
			&& fortified_land(cx)
		{
			cx.gs.scenario.rules.fortification_defence_bonus
		} else {
			0
		};
		if bonus > 0 {
			let frame = WHITE;
			cx.with_surface(surface, |calls, s| {
				s.draw_box(
					calls.es(),
					(bar.left - 1) as u32,
					(bar.top - 1) as u32,
					bar.right as u32,
					bar.bottom as u32,
					frame,
					frame,
				);
			});
		}
	}
	let led = cx.ui.movement_led_sprites[1];
	let (led_width, led_height) = (cx.es.sprites[led].trimmed_width, cx.es.sprites[led].height);
	unit_draw_moves_led(
		cx,
		unit_ref,
		surface,
		(bar.left - led_width + bar.right) / 2,
		bar.top - led_height,
	);
	if !stack {
		return;
	}
	let (ux, uy) = (cx.gs.units[unit_ref].x, cx.gs.units[unit_ref].y);
	// The tile's next unit, which the chain's walk reads on from.
	let mut next = 0;
	let map = &cx.gs.scenario.map;
	let mut id = if map.in_bounds(ux, uy) {
		let t = map.tile(cx.gs, map.tile_index(ux, uy));
		let first = cx.gs.tiles[t].stack_index();
		cx.gs.tile_units.get(first, &mut next)
	} else {
		-1
	};
	if id == -1 {
		return;
	}
	let mut count = 1;
	let mut slot = next;
	let screen = cx.ui.console.id;
	while id != -1 {
		if let Some(other) = find_unit(cx.gs, id)
			&& other != unit_ref
			&& Console::hides_unit(cx, screen, other) == 0
		{
			count += 1;
		}
		let list = &cx.gs.tile_units;
		match &list.slots {
			Some(slots) if (0..=list.last).contains(&slot) => {
				let s = slots[slot as usize];
				slot = s.next;
				id = s.unit;
			}
			_ => {
				slot = -1;
				id = list.no_unit;
			}
		}
	}
	if count <= 1 {
		return;
	}
	for k in 0..count.min(8) {
		let ly = y + 0x1a + 2 * k;
		cx.with_surface(surface, |calls, s| {
			s.line(
				calls.es(),
				(x + 5) as u32,
				ly as u32,
				(x + 8) as u32,
				ly as u32,
				WHITE,
			);
		});
	}
}
