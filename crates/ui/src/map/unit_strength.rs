//! The marks drawn beside a unit on the map: its strength bar, its moves'
//! light and the lines of the units stacked with it.

use civ3_engine::pcx::{Clip, SurfaceOwner};
use civ3_game::biq::unit_type::UnitType;
use civ3_game::game::{Game, clamp_int};
use civ3_game::state::find_unit;
use civ3_game::unit::{Unit, UnitRef};

use crate::engine::form::SurfaceAt;
use crate::main_screen::MainScreen;
use crate::map::map_renderer::with_engine_sprite;
use crate::state::UiCx;

/// jgl's IsRGB565, which picks each colour's form: 1 for RGB565, else
/// RGB555. The top bit makes it a colour, not a palette index.
const black: u32 = 0x8000_0000;

#[derive(Clone, Copy)]
struct Colour {
	rgb565: u32,
	rgb555: u32,
}

const green: Colour = Colour {
	rgb565: 0x8000_07e0,
	rgb555: 0x8000_03e0,
};
const yellow: Colour = Colour {
	rgb565: 0x8000_ffe0,
	rgb555: 0x8000_7fe0,
};
const red: Colour = Colour {
	rgb565: 0x8000_f800,
	rgb555: 0x8000_7c00,
};
const white: Colour = Colour {
	rgb565: 0x8000_ffff,
	rgb555: 0x8000_7fff,
};

fn colour(k: Colour) -> u32 {
	if civ3_jgl::graphsy::is_rgb565() == 1 {
		k.rgb565
	} else {
		k.rgb555
	}
}

/// The type the original shifts its marks left for, by its Civilopedia
/// entry, outside the scenario setup kind 2.
const shifted_type: &[u8] = b"PRTO_Mech_Infantry";

/// The light of the moves left (0x005ba670), for a unit of the screen's
/// player only, drawn at (x, y): the third of movement_led_sprites for none
/// left where its move is not being animated, the second for some, and the
/// first for all of them.
pub fn unit_draw_moves_led(cx: &mut UiCx<'_>, u: UnitRef, surface: SurfaceAt, x: i32, y: i32) {
	let mine = |cx: &UiCx<'_>| {
		cx.gs.units[u].owner
			== cx
				.ui
				.windows
				.part::<MainScreen>(cx.ui.main_screen.id)
				.screen_player
	};
	let led = |cx: &mut UiCx<'_>, k: usize| {
		let sprite = cx.ui.movement_led_sprites[k];
		with_engine_sprite(cx, sprite, surface, |calls, sprite, s| {
			sprite.draw(calls, Some(s), x as u32, y as u32, None);
		});
	};
	if mine(cx) {
		let used = cx.gs.units[u].moves_used;
		let left = (Unit::max_move_points(cx.gs, u) as u32 - used as u32) as i32;
		if left <= 0 && cx.gs.units[u].moving == 0 {
			return led(cx, 2);
		}
	}
	if mine(cx) {
		let used = cx.gs.units[u].moves_used;
		let left = (Unit::max_move_points(cx.gs, u) as u32 - used as u32) as i32;
		let clamped = clamp_int(left, 0, 9999);
		if clamped != Unit::max_move_points(cx.gs, u) {
			return led(cx, 1);
		}
	}
	if mine(cx) {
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
	u: UnitRef,
	surface: SurfaceAt,
	mut x: i32,
	y: i32,
	stack: u32,
) {
	// The tile's next unit, where the original's frame has it.
	let mut next = 0;
	let army = |cx: &UiCx<'_>| {
		let container = cx.gs.units[u].container;
		find_unit(cx.gs, container).filter(|&a| Unit::has_ability(cx.gs, a, UnitType::army as i32))
	};
	if army(cx).is_some() {
		return;
	}
	let r#type = cx.gs.units[u].r#type;
	let entry = civ3_game::state::scenario::unit_type(cx.gs, r#type).civilopedia_entry;
	if !Game::has_setup_kind(cx.gs, 2) && entry.view() == shifted_type {
		x -= 4;
	}
	let most = Unit::max_hit_points(cx.gs, u);
	let hp_left = clamp_int(
		(Unit::max_hit_points(cx.gs, u) as u32 - cx.gs.units[u].damage as u32) as i32,
		0,
		9999,
	);
	let mut per = 5;
	if 5 * most - 1 > 0x28 {
		per = 0x29 / most;
		if per < 2 {
			per = 2;
		}
	}
	let mut height = per * most - 1;
	if height > 0x28 {
		height = 0x28;
	}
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
	if Unit::attack_strength(cx.gs, u) > 0 || Unit::defence_strength(cx.gs, u) > 0 {
		civ3_jgl::graphsy::is_rgb565();
		fill_rect(cx, &bar, black);
		let mut step = bar;
		let damage = cx.gs.units[u].damage;
		let mut fill = if 3 * damage < most || damage == 0 {
			colour(green)
		} else if 3 * damage < 2 * most {
			colour(yellow)
		} else {
			colour(red)
		};
		if most - damage <= 1 {
			fill = colour(red);
		}
		let mut n = hp_left.min(0x14);
		while n > 0 {
			step.top = step.bottom - per + 1;
			fill_rect(cx, &step, fill);
			step.bottom -= per;
			n -= 1;
		}
		let mut bonus = 0;
		if let Some(a) = army(cx) {
			bonus = Unit::fortification_bonus(cx.gs, a);
		} else if civ3_game::state::scenario::unit_type(cx.gs, r#type).unit_class == UnitType::land
		{
			let (ux, uy) = (cx.gs.units[u].x, cx.gs.units[u].y);
			let t = civ3_game::state::map::tile_at(cx.gs, ux, uy);
			if cx.gs.tiles[t].is_water() == 0
				&& cx.gs.units[u].state == Unit::fortified
				&& Unit::moves_left(cx.gs, u) > 0
			{
				bonus = cx.gs.scenario.rules.fortification_defence_bonus;
			}
		}
		if bonus > 0 {
			let frame = colour(white);
			cx.with_surface(surface, |calls, s| {
				s.draw_frame_at(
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
		u,
		surface,
		(bar.left - led_width + bar.right) / 2,
		bar.top - led_height,
	);
	if stack as u8 == 0 {
		return;
	}
	let (ux, uy) = (cx.gs.units[u].x, cx.gs.units[u].y);
	let mut id = -1;
	let map = &cx.gs.scenario.map;
	if map.in_bounds(ux, uy) {
		let t = map.tile(cx.gs, map.tile_index(ux, uy));
		let first = cx.gs.tiles[t].get_unit();
		id = cx.gs.tile_units.get(first, &mut next);
	}
	if id == -1 {
		return;
	}
	let mut count = 1;
	let mut slot = next;
	let screen = cx.ui.main_screen.id;
	while id != -1 {
		if let Some(other) = find_unit(cx.gs, id)
			&& other != u
			&& MainScreen::hides_unit(cx, screen, other) == 0
		{
			count += 1;
		}
		let list = &cx.gs.tile_units;
		match &list.slots {
			Some(slots) if slot >= 0 && slot <= list.last => {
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
	if count > 8 {
		count = 8;
	} else if count <= 1 {
		return;
	}
	let mut ly = y + 0x1a;
	for _ in 0..count {
		cx.with_surface(surface, |calls, s| {
			s.draw_line(
				calls.es(),
				(x + 5) as u32,
				ly as u32,
				(x + 8) as u32,
				ly as u32,
				colour(white),
			);
		});
		ly += 2;
	}
}
