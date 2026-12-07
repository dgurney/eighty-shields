//! The animations' function that the rules' crate takes (the rest are
//! `civ3_engine::graphics::animation`): the load of an effect's animation,
//! which loads its art through `UnitArtRules::load_animation`. An extension
//! trait's, as the units' art is the engine's.

use civ3_base::literals::Text;
use civ3_engine::unit_art::UnitArt;

use crate::engine::graphics::unit_art::{AnimationAt, UnitArtRules};
use crate::state::Cx;

civ3_base::string!(STR_ANIMATION_DISORDER = b"Art\\Animations\\Disorder\\Disorder.ini");
civ3_base::string!(STR_ANIMATION_ERUPTION = b"Art\\Animations\\Eruption\\Eruption.ini");
civ3_base::string!(STR_ANIMATION_FIREWORKS = b"Art\\Animations\\Fireworks\\Fireworks.ini");
civ3_base::string!(STR_ANIMATION_HIT = b"Art\\Animations\\Trajectory\\Hit.ini");
civ3_base::string!(STR_ANIMATION_HIT2 = b"Art\\Animations\\Trajectory\\Hit2.ini");
civ3_base::string!(STR_ANIMATION_HIT3 = b"Art\\Animations\\Trajectory\\Hit3.ini");
civ3_base::string!(STR_ANIMATION_HIT5 = b"Art\\Animations\\Trajectory\\Hit5.ini");
civ3_base::string!(STR_ANIMATION_MISS = b"Art\\Animations\\Trajectory\\Miss.ini");
civ3_base::string!(STR_ANIMATION_PLAGUE = b"Art\\Animations\\Plague\\Plague.ini");
civ3_base::string!(STR_ANIMATION_SMOLDER = b"Art\\Animations\\Smolder\\Smolder.ini");
civ3_base::string!(STR_ANIMATION_WATER_MISS = b"Art\\Animations\\Trajectory\\water Miss.ini");

/// The effects' INIs, by kind less 1.
const EFFECT_PATHS: [Text; 11] = [
	STR_ANIMATION_DISORDER,
	STR_ANIMATION_FIREWORKS,
	STR_ANIMATION_HIT,
	STR_ANIMATION_HIT2,
	STR_ANIMATION_HIT3,
	STR_ANIMATION_HIT5,
	STR_ANIMATION_MISS,
	STR_ANIMATION_WATER_MISS,
	STR_ANIMATION_SMOLDER,
	STR_ANIMATION_ERUPTION,
	STR_ANIMATION_PLAGUE,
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
		let Some(path) = EFFECT_PATHS.get(k as usize) else {
			return k;
		};
		UnitArt::load_animation(cx, path.get(), animation, 0, 0xffff_ffff, 1, true);
		0
	}
}
