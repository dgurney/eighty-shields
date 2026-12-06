//! The animations' function that the rules' crate takes (the rest are
//! `civ3_engine::graphics::animation`): the load of an effect's animation,
//! which loads its art through `UnitArtRules::load_animation`. An extension
//! trait's, as the units' art is the engine's.

use civ3_base::literals::Text;
use civ3_engine::unit_art::UnitArt;

use crate::engine::graphics::unit_art::{AnimationAt, UnitArtRules};
use crate::state::Cx;

civ3_base::string!(str_animation_disorder = b"Art\\Animations\\Disorder\\Disorder.ini");
civ3_base::string!(str_animation_eruption = b"Art\\Animations\\Eruption\\Eruption.ini");
civ3_base::string!(str_animation_fireworks = b"Art\\Animations\\Fireworks\\Fireworks.ini");
civ3_base::string!(str_animation_hit = b"Art\\Animations\\Trajectory\\Hit.ini");
civ3_base::string!(str_animation_hit2 = b"Art\\Animations\\Trajectory\\Hit2.ini");
civ3_base::string!(str_animation_hit3 = b"Art\\Animations\\Trajectory\\Hit3.ini");
civ3_base::string!(str_animation_hit5 = b"Art\\Animations\\Trajectory\\Hit5.ini");
civ3_base::string!(str_animation_miss = b"Art\\Animations\\Trajectory\\Miss.ini");
civ3_base::string!(str_animation_plague = b"Art\\Animations\\Plague\\Plague.ini");
civ3_base::string!(str_animation_smolder = b"Art\\Animations\\Smolder\\Smolder.ini");
civ3_base::string!(str_animation_water_miss = b"Art\\Animations\\Trajectory\\water Miss.ini");

/// The effects' INIs, by kind less 1.
const effect_paths: [Text; 11] = [
	str_animation_disorder,
	str_animation_fireworks,
	str_animation_hit,
	str_animation_hit2,
	str_animation_hit3,
	str_animation_hit5,
	str_animation_miss,
	str_animation_water_miss,
	str_animation_smolder,
	str_animation_eruption,
	str_animation_plague,
];

pub trait UnitArtEffects {
	/// The animation of effect `kind` (1 to 11: disorder, fireworks, the
	/// hits, the misses, smoulder, eruption, plague) loaded, without a
	/// player; a kind outside them returns its index and loads nothing.
	fn load_effect(cx: &mut Cx<'_>, animation: AnimationAt, kind: i32) -> u32;
}

impl UnitArtEffects for UnitArt {
	fn load_effect(cx: &mut Cx<'_>, animation: AnimationAt, kind: i32) -> u32 {
		let k = (kind as u32).wrapping_sub(1);
		let Some(path) = effect_paths.get(k as usize) else {
			return k;
		};
		UnitArt::load_animation(cx, path.get(), animation, 0, 0xffff_ffff, 1, true);
		0
	}
}
