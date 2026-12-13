//! The interface's part of unit art: the units' animations stepped by the
//! animator, which only the animator calls and which reads the animator's
//! marker.

use civ3_base::literals::source::FLOAT_HALF;
use civ3_engine::animation::Animation;
use civ3_engine::unit_art::UnitArt;
use civ3_game::biq::unit_type::UnitPrototype;
use civ3_game::engine::graphics::unit_art::AnimationAt;
use civ3_game::state::find_unit;
use civ3_game::unit::{Unit, UnitRef};

use crate::engine::graphics::animation_step::AnimationStep;
use crate::map::animator::with_marker;
use crate::state::UiCx;

/// The interface's steps of the engine's unit art, as associated functions
/// of its type.
pub trait UnitArtSteps {
	/// UnitArt::step_animations(seconds, units, count, animations)
	/// (0x00405fc0): the step's seconds (the default step's for more than
	/// half a second, as the x87's compare leaves its condition codes), then
	/// the animator's marker, each of the first `count` units of `units`
	/// with an id and its art held, an army's best defender where the unit
	/// is an army that is not dead (its id dropped where the list has no
	/// such unit holding its art) and each animation of `animations` that
	/// holds its art, each stepped by its slot 4 (Animation::advance_time).
	fn step_animations(
		cx: &mut UiCx<'_>,
		seconds_bits: u32,
		units: &[Option<UnitRef>],
		count: i32,
		animations: &[AnimationAt],
	);
}

impl UnitArtSteps for UnitArt {
	fn step_animations(
		cx: &mut UiCx<'_>,
		seconds_bits: u32,
		units: &[Option<UnitRef>],
		count: i32,
		animations: &[AnimationAt],
	) {
		let seconds = f64::from(f32::from_bits(seconds_bits));
		let half = f64::from(FLOAT_HALF);
		// fcom sets C0|C3 for <= or unordered (NaN), keeping the incoming
		// bits.
		let art = &mut cx.es.unit_art;
		let bits = if !(seconds > half) {
			seconds_bits
		} else {
			art.default_step_bits()
		};
		art.set_step_bits(bits);
		let step = cx.es.unit_art.step_bits();
		with_marker(cx, |cx, marker| {
			Animation::advance_time(cx, marker, step);
		});
		for i in 0..count {
			let u = units[i as usize].expect("an animated unit");
			if cx.gs.units[u].id < 0 {
				continue;
			}
			if cx.gs.units[u].animation.holds_art != 0 {
				let step = cx.es.unit_art.step_bits();
				Animation::advance_time(cx, AnimationAt::Unit(u), step);
			}
			if !Unit::has_ability(cx.gs, u, UnitPrototype::ARMY as i32) {
				continue;
			}
			let left = Unit::max_hit_points(cx.gs, u) - cx.gs.units[u].damage;
			if left <= 0 {
				continue;
			}
			let top = cx.gs.units[u].army_top_defender;
			if top == -1 || top < 0 || top > cx.gs.unit_list.last {
				continue;
			}
			match find_unit(cx.gs, top) {
				Some(defender) if cx.gs.units[defender].animation.holds_art != 0 => {
					let step = cx.es.unit_art.step_bits();
					Animation::advance_time(cx, AnimationAt::Unit(defender), step);
				}
				_ => cx.gs.units[u].army_top_defender = -1,
			}
		}
		for &at in animations {
			if holds_art(cx, at) {
				let step = cx.es.unit_art.step_bits();
				Animation::advance_time(cx, at, step);
			}
		}
	}
}

/// Whether the animation at `at` holds its art.
pub(crate) fn holds_art(cx: &UiCx<'_>, at: AnimationAt) -> bool {
	animation(cx, at).holds_art != 0
}

/// The animation at its place.
pub(crate) fn animation<'a>(cx: &'a UiCx<'_>, at: AnimationAt) -> &'a Animation {
	match at {
		AnimationAt::Unit(u) => &cx.gs.units[u].animation,
		AnimationAt::TileEffect(e) => &cx.gs.tile_effect_arena[e].animation,
		AnimationAt::City(c) => &cx.gs.cities[c].animation,
		AnimationAt::Engine(h) => &cx.es.animations[h],
	}
}

/// The animation at its place, to change.
pub(crate) fn animation_mut<'a>(cx: &'a mut UiCx<'_>, at: AnimationAt) -> &'a mut Animation {
	match at {
		AnimationAt::Unit(u) => &mut cx.gs.units[u].animation,
		AnimationAt::TileEffect(e) => &mut cx.gs.tile_effect_arena[e].animation,
		AnimationAt::City(c) => &mut cx.gs.cities[c].animation,
		AnimationAt::Engine(h) => &mut cx.es.animations[h],
	}
}
