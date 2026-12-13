//! The unit art's functions that the rules' crate takes: those that walk the
//! units, read the scenario's art paths or reach the animator and the screen
//! player. The units' art is the engine's (`civ3_engine::unit_art::UnitArt`),
//! so its methods here are an extension trait's, called as its own are
//! (`UnitArt::load_animation(cx, …)` with `UnitArtRules` in scope).
//!
//! The engine's INI reader finds the files its INI names through
//! `ArtPaths`, which `ScenarioPaths` implements with the scenario's search:
//! the game's state and the interface, beside the engine's state that the
//! reader holds and lends to each search.

use civ3_engine::animation::{Animation, AnimationInfo, AnimationRef, UnitTypeArt, UnitTypeArtRef};
use civ3_engine::graphics::unit_art::{erase, push_back};
use civ3_engine::list_template::ListNodeRef;
use civ3_engine::state::EngineState;
use civ3_engine::unit_art::{ArtPaths, UnitArt};

use crate::city::CityRef;
use crate::interface::Interface;
use crate::scenario::Scenario;
use crate::state::{Cx, GameState, find_unit, scenario};
use crate::tile_effect::TileEffectRef;
use crate::unit::{Unit, UnitRef};

/// An animation that the units' art loads into, by what holds it: a unit,
/// a tile's effect, a city (its disorder's, fireworks' and plague's), or the
/// engine's arena (a frame's, which the animator lists, or the
/// interface's).
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum AnimationAt {
	Unit(UnitRef),
	TileEffect(TileEffectRef),
	City(CityRef),
	Engine(AnimationRef),
}

/// The scenario's search (`Scenario::resolve`) as the engine's INI reader
/// asks it: the game's state and the interface, with the engine's state
/// that the reader lends to each search.
pub struct ScenarioPaths<'a> {
	pub gs: &'a mut GameState,
	pub ui: &'a mut dyn Interface,
}

impl ArtPaths for ScenarioPaths<'_> {
	fn resolve(&mut self, es: &mut EngineState, name: &[u8], fatal: bool) -> Vec<u8> {
		let mut cx = Cx {
			gs: &mut *self.gs,
			es,
			ui: &mut *self.ui,
		};
		Scenario::resolve(&mut cx, name, fatal).to_vec()
	}
}

/// `name` as the scenario resolves it, copied out of the scenario's buffer
/// that the next search writes.
fn resolve(cx: &mut Cx<'_>, name: &[u8]) -> Vec<u8> {
	Scenario::resolve(cx, name, true).to_vec()
}

/// The animation at its place, with the engine's state beside it. An
/// animation of the engine's arena is taken out for the call, which reaches
/// only the engine's sounds and arts, and put back.
fn with_animation<R>(
	gs: &mut GameState,
	es: &mut EngineState,
	at: AnimationAt,
	f: impl FnOnce(&mut Animation, &mut EngineState) -> R,
) -> R {
	match at {
		AnimationAt::Unit(u) => f(&mut gs.units[u].animation, es),
		AnimationAt::TileEffect(e) => f(&mut gs.tile_effect_arena[e].animation, es),
		AnimationAt::City(c) => f(&mut gs.cities[c].animation, es),
		AnimationAt::Engine(h) => {
			let mut a = std::mem::take(&mut es.animations[h]);
			let r = f(&mut a, es);
			es.animations[h] = a;
			r
		}
	}
}

/// A player's race, as UnitArt::load_animation reads it.
fn race_of(gs: &GameState, player: i32) -> i32 {
	gs.players[player as usize].race
}

/// The art a unit's animation holds, which every unit placed has.
fn unit_art_of(gs: &GameState, u: UnitRef) -> UnitTypeArtRef {
	gs.units[u]
		.animation
		.art()
		.expect("a placed unit's animation has its art")
}

/// The nodes of a list of the units' art, from the one after its head up
/// to the head, which links the list into a ring.
fn list_nodes(
	es: &EngineState,
	head: ListNodeRef<UnitTypeArt>,
) -> impl Iterator<Item = ListNodeRef<UnitTypeArt>> + '_ {
	let first = es.unit_art_nodes[head]
		.next
		.expect("a list's head is linked");
	std::iter::successors(Some(first), |&node| {
		Some(es.unit_art_nodes[node].next.expect("a linked node"))
	})
	.take_while(move |&node| node != head)
}

/// The animation kind of a worker's job (the jump table at 0x00406984).
fn worker_kind(job: u32) -> i32 {
	match job {
		0 => 0x0e,
		1 | 8 => 0x0f,
		2 | 0xc => 0x0b,
		3 | 4 => 0x0d,
		5 => 0x12,
		6 => 0x11,
		7 => 0x10,
		_ => 1,
	}
}

pub trait UnitArtRules {
	/// (0x004062a0) The animation's old art let go; the unit type's art of
	/// the INI at `path` (as the scenario resolves it), the loaded one of
	/// that path (out of the released list, where it was, with its
	/// countdown ended) or one made and read now (none where its read
	/// fails), one user more; then the animation's flags, its owner's race
	/// and its art, which it holds, and, where asked, its kinds' sounds.
	fn load_animation(
		cx: &mut Cx<'_>,
		path: &[u8],
		animation: AnimationAt,
		player: i32,
		flags: u32,
		unused: u32,
		sounds: bool,
	);

	/// (0x004068e0, `this` the units' art, which it reads not) The
	/// animation kind of a worker's job, which the unit's animation plays
	/// from a random frame of the C runtime's rand where it plays another; a
	/// unit whose kind is held (Unit::has_animation_focus) has it queued instead.
	fn set_worker_animation(cx: &mut Cx<'_>, unit: UnitRef, job: u32);

	/// (0x004069c0) The idle kind queued.
	fn clear_worker_animation(gs: &mut GameState, unit: UnitRef);

	/// The refresh (0x00406120): each released art's countdown one less,
	/// and an art whose countdown ends deleted (its slot 0) and taken out
	/// of the loaded list, and out of the released one.
	fn refresh(es: &mut EngineState);

	/// (0x00406b40) Where the scenario gives the unit another animation's
	/// INI for its owner's era than its art's, the unit's hold on its art
	/// let go and the other loaded, with its sounds.
	fn refresh_unit(cx: &mut Cx<'_>, unit: UnitRef);
}

impl UnitArtRules for UnitArt {
	fn load_animation(
		cx: &mut Cx<'_>,
		path: &[u8],
		animation: AnimationAt,
		player: i32,
		flags: u32,
		_unused: u32,
		sounds: bool,
	) {
		with_animation(cx.gs, cx.es, animation, |a, es| {
			UnitArt::release_animation(es, a)
		});
		let resolved = resolve(cx, path);
		let es = &mut *cx.es;
		let loaded = es.unit_art.loaded.expect("the units' art's lists");
		let found = list_nodes(es, loaded)
			.map(|node| es.unit_art_nodes[node].value.expect("a loaded art"))
			.find(|&held| AnimationInfo::file_name(es, held) == Some(&resolved[..]));
		let art = if let Some(held) = found {
			if es.unit_type_arts[held].release_countdown > 0 {
				let released = es.unit_art.released.expect("the units' art's lists");
				let mut at = es.unit_art_nodes[released]
					.next
					.expect("a list's head is linked");
				while at != released {
					let next = es.unit_art_nodes[at].next.expect("a linked node");
					if es.unit_art_nodes[at].value == Some(held) {
						let mut size = es.unit_art.released_count;
						erase(es, at, &mut size);
						es.unit_art.released_count = size;
					}
					at = next;
				}
				es.unit_type_arts[held].release_countdown = 0;
			}
			es.unit_type_arts[held].users += 1;
			held
		} else {
			let made = cx.es.unit_type_arts.insert(UnitTypeArt::new());
			cx.es.unit_type_arts[made].init();
			let mut paths = ScenarioPaths {
				gs: &mut *cx.gs,
				ui: &mut *cx.ui,
			};
			UnitTypeArt::load_data(cx.es, &mut paths, made, path, flags);
			let es = &mut *cx.es;
			let mut size = es.unit_art.loaded_count;
			push_back(es, loaded, &mut size, made);
			es.unit_art.loaded_count = size;
			es.unit_type_arts[made].users += 1;
			made
		};
		let race = race_of(cx.gs, player);
		with_animation(cx.gs, cx.es, animation, |a, es| {
			a.art_load_flags = flags as i32;
			a.set_team_number(race);
			a.link(es, Some(art));
			a.holds_art = 1;
			if sounds {
				a.load_sounds(es);
			}
		});
	}

	fn set_worker_animation(cx: &mut Cx<'_>, unit: UnitRef, job: u32) {
		let kind = worker_kind(job);
		let u = &mut cx.gs.units[unit];
		let a = &mut u.animation;
		if a.status.current_animation == kind {
			return;
		}
		if u.has_animation_focus != 0 {
			a.status.set_required_animation(kind);
			return;
		}
		a.status.current_animation = kind;
		let info = a.info.expect("a unit's animation has its art");
		let frames = cx.es.unit_type_arts[info].anim_length(kind);
		let r = cx.es.rand.rand() as i32;
		let a = &mut cx.gs.units[unit].animation;
		a.frame = civ3_base::x86::checked_rem(r, frames, "UnitArt::set_worker_animation");
		a.status.set_required_animation(0);
	}

	fn clear_worker_animation(gs: &mut GameState, unit: UnitRef) {
		gs.units[unit]
			.animation
			.status
			.set_required_animation(Animation::IDLE);
	}

	fn refresh(es: &mut EngineState) {
		let released = es.unit_art.released.expect("the units' art's lists");
		let mut node = es.unit_art_nodes[released]
			.next
			.expect("a list's head is linked");
		while node != released {
			let art = es.unit_art_nodes[node].value.expect("a released art");
			es.unit_type_arts[art].release_countdown -= 1;
			if es.unit_type_arts[art].release_countdown != 0 {
				node = es.unit_art_nodes[node].next.expect("a linked node");
				continue;
			}
			let loaded = es.unit_art.loaded.expect("the units' art's lists");
			let found = list_nodes(es, loaded).find(|&at| es.unit_art_nodes[at].value == Some(art));
			if let Some(at) = found {
				UnitTypeArt::delete_with(es, art, true);
				let mut size = es.unit_art.loaded_count;
				erase(es, at, &mut size);
				es.unit_art.loaded_count = size;
			}
			let next = es.unit_art_nodes[node].next.expect("a linked node");
			let mut size = es.unit_art.released_count;
			erase(es, node, &mut size);
			es.unit_art.released_count = size;
			node = next;
		}
	}

	fn refresh_unit(cx: &mut Cx<'_>, unit: UnitRef) {
		let owner = cx.gs.units[unit].owner;
		let era = cx.gs.players[owner as u32 as usize].era;
		let mut path = *cx.es.temp_str;
		let found = Scenario::animation_path(cx, unit, era, path.data_mut());
		*cx.es.temp_str = path;
		if !found {
			return;
		}
		let art = cx.gs.units[unit].animation.art();
		let resolved = resolve(cx, path.view());
		let name = art.and_then(|art| AnimationInfo::file_name(cx.es, art));
		if name == Some(&resolved[..]) {
			return;
		}
		UnitArt::release_animation(cx.es, &mut cx.gs.units[unit].animation);
		let owner = cx.gs.units[unit].owner;
		UnitArt::load_animation(
			cx,
			path.view(),
			AnimationAt::Unit(unit),
			owner,
			0xffff_ffff,
			1,
			true,
		);
	}
}

/// (0x004f4ea0, at the turn's end) Of the units of `player` but the screen
/// player's that are fortified and whose art has the fortify kind, those
/// that play another play it from its last frame facing 3, or have it
/// queued where their kind is held.
pub fn update_ai_fortification(cx: &mut Cx<'_>, player: i32) {
	for id in 0..=cx.gs.unit_list.last {
		let Some(u) = find_unit(cx.gs, id) else {
			continue;
		};
		let owner = cx.gs.units[u].owner;
		if owner == cx.ui.screen_player() || owner != player {
			continue;
		}
		if cx.gs.units[u].orders != Unit::FORTIFIED {
			continue;
		}
		let art = unit_art_of(cx.gs, u);
		if cx.es.unit_type_arts[art].anim_exists(Animation::FORTIFY as u32) == 0 {
			continue;
		}
		let held = cx.gs.units[u].has_animation_focus != 0;
		let a = &mut cx.gs.units[u].animation;
		if a.status.current_animation == Animation::FORTIFY {
			continue;
		}
		if held {
			a.status.required_direction = 3;
			a.status.set_required_animation(Animation::FORTIFY);
			continue;
		}
		a.status.current_direction = 3;
		a.status.current_animation = Animation::FORTIFY;
		let info = a.info.expect("a unit's animation has its art");
		a.frame = cx.es.unit_type_arts[info].anim_length(Animation::FORTIFY) - 1;
		a.status.set_required_animation(0);
	}
}

/// Their fortifications' ends (0x004f4f70, as the turn starts): of the
/// same players' units, those that play the fortify kind play the idle one
/// from its frame 1, no longer held at its last frame, or have it queued
/// where their kind is held, in which case the animator runs once
/// afterwards, as if animating.
pub fn clear_ai_fortification(cx: &mut Cx<'_>, player: i32) {
	let mut queued = false;
	for id in 0..=cx.gs.unit_list.last {
		let Some(u) = find_unit(cx.gs, id) else {
			continue;
		};
		let owner = cx.gs.units[u].owner;
		if owner == cx.ui.screen_player() || owner != player {
			continue;
		}
		let held = cx.gs.units[u].has_animation_focus != 0;
		let a = &mut cx.gs.units[u].animation;
		if a.status.current_animation != Animation::FORTIFY {
			continue;
		}
		if held {
			a.status.set_required_animation(Animation::IDLE);
			queued = true;
			continue;
		}
		a.status.current_animation = Animation::IDLE;
		a.holds_last_frame = 0;
		a.frame = 1;
		a.status.set_required_animation(0);
	}
	if !queued {
		return;
	}
	cx.ui.set_animating(true);
	cx.ui.run_animations(cx.gs, cx.es);
	cx.ui.set_animating(false);
}

/// (0x0058ff50) The units' animations after a load: a fortified unit whose
/// art has the fortify kind and that is in no army plays it from its last
/// frame; another, with a job, of a type with the workers' AI strategy
/// (bit 12), plays its job's (UnitArt::set_worker_animation).
pub fn init_unit_animations(cx: &mut Cx<'_>) {
	for id in 0..=cx.gs.unit_list.last {
		let Some(u) = find_unit(cx.gs, id) else {
			continue;
		};
		let art = unit_art_of(cx.gs, u);
		if cx.gs.units[u].orders == Unit::FORTIFIED
			&& cx.es.unit_type_arts[art].anim_exists(Animation::FORTIFY as u32) != 0
			&& Unit::containing_army(cx.gs, u).is_none()
		{
			let a = &mut cx.gs.units[u].animation;
			a.status.current_animation = Animation::FORTIFY;
			let info = a.info.expect("a unit's animation has its art");
			a.frame = cx.es.unit_type_arts[info].anim_length(Animation::FORTIFY) - 1;
			a.status.set_required_animation(0);
			continue;
		}
		let job = cx.gs.units[u].job;
		if job == -1 {
			continue;
		}
		let r#type = cx.gs.units[u].r#type;
		if scenario::unit_type(cx.gs, r#type).ai_strategies >> 12 & 1 == 0 {
			continue;
		}
		UnitArt::set_worker_animation(cx, u, job as u32);
	}
}

#[cfg(test)]
mod tests {
	use std::{collections::BTreeMap, fmt::Write};

	use civ3_base::text::cstr;
	use civ3_engine::animation::Animation;

	use super::*;
	use crate::biq::era::Era;
	use crate::biq::unit_type::UnitPrototype;
	use crate::testing::{Headless, files};

	/// A scratch folder of the test's own, removed when it ends.
	struct Scratch(std::path::PathBuf);

	impl Drop for Scratch {
		fn drop(&mut self) {
			let _ = std::fs::remove_dir_all(&self.0);
		}
	}

	/// The unit entries of the install's Conquests icons' file: each
	/// #ANIMNAME_ key cut at its era and its variant, in the file's order,
	/// once each.
	fn icon_entries(install: &std::path::Path) -> Vec<Vec<u8>> {
		let icons = std::fs::read(install.join("Conquests/Text/PediaIcons.txt")).unwrap();
		let mut entries: Vec<Vec<u8>> = Vec::new();
		for line in icons.split(|&b| b == b'\n') {
			let line = line.strip_suffix(b"\r").unwrap_or(line);
			let Some(mut e) = line.strip_prefix(b"#ANIMNAME_") else {
				continue;
			};
			if let Some(at) = e.windows(6).position(|w| w == b"_ERAS_") {
				e = &e[..at];
			}
			for variant in [&b"_SCI"[..], b"_SLAVE"] {
				if e.len() > variant.len() && e.ends_with(variant) {
					e = &e[..e.len() - variant.len()];
				}
			}
			if !entries.iter().any(|x| x == e) && e.len() < 32 {
				entries.push(e.to_vec());
			}
		}
		entries
	}

	/// Formats an animation and its art for expected-output comparison:
	/// identifies the art by the first animation that loaded it, or `-1` when
	/// checking after freed arts may have been reallocated.
	fn describe(
		out: &mut String,
		es: &EngineState,
		firsts: Option<&[UnitTypeArtRef]>,
		a: &Animation,
	) {
		write!(
			out,
			"anim {} {} {} {}",
			a.art_load_flags,
			a.team_number,
			a.holds_art,
			u8::from(a.info.is_some())
		)
		.unwrap();
		let Some(art) = a.art() else {
			out.push('\n');
			return;
		};
		let first = firsts.map_or(-1, |f| f.iter().position(|&f| f == art).unwrap() as i64);
		let t = &es.unit_type_arts[art];
		let text = |b: &[u8]| String::from_utf8_lossy(b).into_owned();
		write!(
			out,
			" art {first} {} {} {} {} {} {} {} {} {} {} {} {} {} {}",
			text(t.path.as_deref().unwrap_or(b"-")),
			text(t.palette_path.view()),
			t.normal_speed,
			t.fast_speed,
			t.version,
			t.show_launch,
			t.show_drop,
			t.show_attack_once,
			t.width,
			t.height,
			t.trimmed_width,
			t.trimmed_height,
			t.users,
			t.release_countdown
		)
		.unwrap();
		for k in 0..19 {
			write!(
				out,
				" {}:{}:{:08x}:{}{}{}:{}",
				k,
				t.anim_length(k),
				t.frame_lengths.items()[k as usize].stored(),
				t.anim_exists(k as u32),
				t.flcs2
					.items()
					.get(k as usize)
					.map_or(2, |f| u8::from(f.is_some())),
				u8::from(t.sounds.items()[k as usize].is_some()),
				text(t.sound_paths[k as usize].as_deref().unwrap_or(b"-"))
			)
			.unwrap();
		}
		writeln!(out, " loaded {}", t.loaded.count).unwrap();
	}

	fn assert_loaded(a: &Animation) {
		assert_eq!(a.art_load_flags, u32::MAX as i32);
		assert_eq!(a.team_number, 0);
		assert_eq!(a.holds_art, 1);
		assert!(a.art().is_some());
	}

	/// Loads every unit entry from the install's icons file in the first and
	/// last eras, releases a third of the animations, runs eleven refreshes to
	/// free unreferenced arts, and reloads the first entry. Checks the art and
	/// animation data against readable expected output, and the sharing, release,
	/// unload, and reload invariants directly. Without `CIV3_DIR` the test does
	/// nothing.
	#[test]
	fn install_unit_arts_match_expected() {
		let Some(install) = std::env::var_os("CIV3_DIR") else {
			return;
		};
		let install = std::fs::canonicalize(install).unwrap();
		let scratch =
			Scratch(std::env::temp_dir().join(format!("civ3-unit-art-{}", std::process::id())));
		std::fs::create_dir_all(&scratch.0).unwrap();
		let _files = files(&install, Some(&scratch.0));
		let entries = icon_entries(&install);

		let mut es = Box::new(EngineState::new());
		// The global text reader and the units' art as their static
		// constructors make them.
		civ3_engine::text::text_fields::text_reader_global_construct(&mut es);
		es.unit_art = UnitArt::new(&mut es);
		let mut gs = GameState::new(&mut es);
		let mut ui = Headless::default();
		gs.scenario.unit_types = Some(
			entries
				.iter()
				.map(|e| {
					let mut t = UnitPrototype::default();
					t.civilopedia_entry.assign(e);
					t
				})
				.collect(),
		);
		gs.scenario.unit_type_count = entries.len() as i32;
		gs.scenario.eras = Some(
			[&b"ERAS_Ancient_Times"[..], b"ERAS_Modern_Era"]
				.iter()
				.map(|name| {
					let mut era = Era::default();
					era.civilopedia_entry.assign(name);
					era
				})
				.collect(),
		);
		gs.players[0].race = 0;
		let mut cx = Cx {
			gs: &mut gs,
			es: &mut es,
			ui: &mut ui,
		};

		let mut out = String::new();
		let mut animations = Vec::new();
		let mut firsts = Vec::new();
		let mut paths = Vec::new();
		let mut arts_by_ini = BTreeMap::new();
		let mut users: BTreeMap<UnitTypeArtRef, i32> = BTreeMap::new();
		for t in 0..entries.len() as i32 {
			for era in 0..2 {
				let mut path = [0u8; 0x1000];
				Scenario::type_art_path(&mut cx, t, era, &mut path);
				paths.push(cstr::view(&path).to_vec());
			}
		}
		for (i, path) in paths.iter().enumerate() {
			let a = cx.es.animations.insert(Animation::default());
			let sounds = i % 2 == 1;
			UnitArt::load_animation(
				&mut cx,
				path,
				AnimationAt::Engine(a),
				0,
				0xffff_ffff,
				1,
				sounds,
			);
			let animation = &cx.es.animations[a];
			assert_loaded(animation);
			let art = animation.art().unwrap();
			let ini = AnimationInfo::file_name(cx.es, art)
				.expect("a loaded art has its INI path")
				.to_vec();
			if let Some(previous) = arts_by_ini.insert(ini, art) {
				assert_eq!(previous, art, "an INI has one shared art");
			}
			*users.entry(art).or_default() += 1;
			if !firsts.contains(&art) {
				firsts.push(art);
			}
			animations.push(a);
		}
		assert_eq!(animations.len(), 252);
		assert_eq!(firsts.len(), 130);
		assert_eq!(arts_by_ini.len(), firsts.len());
		assert_eq!(
			(cx.es.unit_art.loaded_count, cx.es.unit_art.released_count),
			(firsts.len() as u32, 0)
		);
		for (&art, &expected) in &users {
			let t = &cx.es.unit_type_arts[art];
			assert_eq!(t.users, expected);
			assert_eq!(t.release_countdown, 0);
		}
		for &a in &animations {
			describe(&mut out, cx.es, Some(&firsts), &cx.es.animations[a]);
		}
		let lists = |es: &EngineState| {
			format!(
				"lists {} {}\n",
				es.unit_art.loaded_count, es.unit_art.released_count
			)
		};
		out += &lists(cx.es);

		let mut unreferenced = Vec::new();
		for (i, &a) in animations.iter().enumerate() {
			if i % 3 != 0 {
				continue;
			}
			let art = cx.es.animations[a].art().unwrap();
			let mut animation = std::mem::take(&mut cx.es.animations[a]);
			UnitArt::release_animation(cx.es, &mut animation);
			assert_eq!(animation.holds_art, 0);
			assert_eq!(animation.art(), Some(art));
			assert!(animation.sounds.iter().all(|sound| sound.is_none()));
			cx.es.animations[a] = animation;
			let remaining = users
				.get_mut(&art)
				.expect("each animation's art is counted");
			*remaining -= 1;
			if *remaining == 0 {
				unreferenced.push(art);
			}
		}
		assert_eq!(cx.es.unit_art.loaded_count, firsts.len() as u32);
		assert_eq!(cx.es.unit_art.released_count, unreferenced.len() as u32);
		for (&art, &expected) in &users {
			let t = &cx.es.unit_type_arts[art];
			assert_eq!(t.users, expected);
			assert_eq!(t.release_countdown, if expected == 0 { 10 } else { 0 });
		}
		out += &lists(cx.es);

		for refresh in 1..=11 {
			UnitArt::refresh(cx.es);
			if refresh < 10 {
				for &art in &unreferenced {
					assert_eq!(cx.es.unit_type_arts[art].release_countdown, 10 - refresh);
				}
			} else {
				for &art in &unreferenced {
					assert!(!cx.es.unit_type_arts.contains(art));
				}
			}
			let unloaded = if refresh < 10 { 0 } else { unreferenced.len() };
			assert_eq!(
				cx.es.unit_art.loaded_count,
				(firsts.len() - unloaded) as u32
			);
			let released = if refresh < 10 {
				unreferenced.len() as u32
			} else {
				0
			};
			assert_eq!(cx.es.unit_art.released_count, released);
			out += &lists(cx.es);
		}

		let first_art = cx.es.animations[animations[0]].art().unwrap();
		let first_was_loaded = cx.es.unit_type_arts.contains(first_art);
		let previous_users = if first_was_loaded {
			cx.es.unit_type_arts[first_art].users
		} else {
			0
		};
		let loaded_before = cx.es.unit_art.loaded_count;
		let again = cx.es.animations.insert(Animation::default());
		UnitArt::load_animation(
			&mut cx,
			&paths[0],
			AnimationAt::Engine(again),
			0,
			0xffff_ffff,
			1,
			true,
		);
		assert_loaded(&cx.es.animations[again]);
		let reloaded = cx.es.animations[again].art().unwrap();
		if first_was_loaded {
			assert_eq!(reloaded, first_art, "reload shares the loaded INI art");
		} else {
			assert_ne!(reloaded, first_art, "reload allocates a fresh art");
		}
		assert_eq!(cx.es.unit_type_arts[reloaded].users, previous_users + 1);
		assert_eq!(cx.es.unit_type_arts[reloaded].release_countdown, 0);
		assert_eq!(
			cx.es.unit_art.loaded_count,
			loaded_before + u32::from(!first_was_loaded)
		);
		assert_eq!(cx.es.unit_art.released_count, 0);
		describe(&mut out, cx.es, None, &cx.es.animations[again]);
		out += &lists(cx.es);

		assert!(ui.errors.is_empty(), "every entry is the file's");
		crate::testing::assert_expected(
			"unit_art_expected.txt",
			&out,
			include_str!("unit_art_expected.txt"),
		);
	}
}
