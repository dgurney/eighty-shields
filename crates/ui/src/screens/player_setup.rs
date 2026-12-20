//! The player setup screen's life, run and lists (`crate::player_setup`).

use civ3_base::x86::bit;
use civ3_engine::flc::Sprite;
use civ3_engine::pcx::{Buffer, BufferClass, BufferOwner};
use civ3_engine::regions::WindowId;
use civ3_game::biq::leader::LeaderInfo;
use civ3_game::game::{Game, clamp_int};
use civ3_game::new_game::CustomLeaderInfo;
use civ3_game::state::{labels, scenario};

use crate::art_loader::{destruct_sprite, release_sprite};
use crate::controls::FlatButton;
use crate::controls::list_box::list_part_set_fonts;
use crate::controls::ui_styles::font_get;
use crate::controls::window::window_show;
use crate::dispatch;
use crate::engine::form::{GraphicWindow, ModalPoll, SurfaceAt};
use crate::engine::window::message_pump::do_all_tasks;
use crate::picker::{ComboBox, ComboBoxClass, ComboBoxRef};
use crate::player_setup::{PlayerSetup, PlayerSetupComboBox};
use crate::popup::popup_reset::close_popups;
use crate::state::UiCx;

pub(crate) fn setup<'a>(cx: &'a UiCx<'_>, id: WindowId) -> &'a PlayerSetup {
	cx.ui.windows.part::<PlayerSetup>(id)
}

pub(crate) fn setup_mut<'a>(cx: &'a mut UiCx<'_>, id: WindowId) -> &'a mut PlayerSetup {
	cx.ui.windows.part_mut::<PlayerSetup>(id)
}

pub(crate) fn map_civs(cx: &UiCx<'_>) -> i32 {
	cx.gs.scenario.map.civ_count
}

pub(crate) fn civilization_count(cx: &UiCx<'_>) -> i32 {
	cx.gs.scenario.civilization_count
}

pub(crate) fn difficulty_count(cx: &UiCx<'_>) -> i32 {
	cx.gs.scenario.difficulty_count
}

/// The scenario's leader `k`; none past its table, which the original reads
/// past where a scenario's map has more players than leaders.
pub(crate) fn leader_at<'a>(cx: &'a UiCx<'_>, k: i32) -> Option<&'a LeaderInfo> {
	cx.gs
		.scenario
		.leaders
		.as_ref()
		.and_then(|leaders| leaders.get(k as u32 as usize))
}

/// Whether the scenario has leaders and one of them is the human's.
pub(crate) fn has_human_leader(cx: &UiCx<'_>) -> bool {
	cx.gs.scenario.leader_count > 0 && cx.gs.scenario.first_human_player > -1
}

/// The other players the screen shows: as many as the map has players, of
/// the scenario's civilizations less random, but the first.
pub(crate) fn players(cx: &UiCx<'_>) -> i32 {
	map_civs(cx).min(civilization_count(cx) - 1) - 1
}

pub(crate) fn playable(cx: &UiCx<'_>, civ: i32) -> bool {
	cx.gs.scenario.game_setup.is_playable(civ)
}

/// Another player's civilization, of the run's array.
pub(crate) fn civ_of(cx: &UiCx<'_>, id: WindowId, k: i32) -> i32 {
	setup(cx, id)
		.civs
		.as_ref()
		.expect("the run's players' civilizations")[k as usize]
}

pub(crate) fn set_civ_of(cx: &mut UiCx<'_>, id: WindowId, k: i32, civ: i32) {
	setup_mut(cx, id)
		.civs
		.as_mut()
		.expect("the run's players' civilizations")[k as usize] = civ;
}

/// A civilization's name, as the scenario's record gives it.
pub(crate) fn civ_name(cx: &mut UiCx<'_>, civ: i32) -> Vec<u8> {
	scenario::civilization(cx.gs, civ).name(cx.es).to_vec()
}

/// A label's text, as the text buffer checks it.
pub(crate) fn label(cx: &UiCx<'_>, offset: u32) -> Option<Vec<u8>> {
	labels::get(cx.gs, cx.es, offset).map(<[u8]>::to_vec)
}

/// The picker of the screen's other player `k`.
pub(crate) fn picker(cx: &UiCx<'_>, id: WindowId, k: i32) -> ComboBoxRef {
	setup(cx, id).pickers[k as usize].picker
}

/// A player setup picker's own fields.
pub(crate) fn picker_fields<'a>(cx: &'a UiCx<'_>, combo: ComboBoxRef) -> &'a PlayerSetupComboBox {
	match &cx.ui.windows.pickers[combo].class {
		ComboBoxClass::PlayerSetupComboBox(own) => own,
		_ => panic!("{combo:?} is no player setup picker"),
	}
}

pub(crate) fn picker_fields_mut<'a>(
	cx: &'a mut UiCx<'_>,
	combo: ComboBoxRef,
) -> &'a mut PlayerSetupComboBox {
	match &mut cx.ui.windows.pickers[combo].class {
		ComboBoxClass::PlayerSetupComboBox(own) => own,
		_ => panic!("{combo:?} is no player setup picker"),
	}
}

/// The fonts of a picker's drop list and field: the 14's.
pub(crate) fn picker_fonts(cx: &mut UiCx<'_>, combo: ComboBoxRef) {
	let (drop, field) = {
		let base = &cx.ui.windows.pickers[combo].picker;
		(base.list_box.id, base.top_bar.id)
	};
	let list_font = font_get(cx, 0xe, 0);
	list_part_set_fonts(cx, drop, list_font, None, None);
	let main_font = font_get(cx, 0xe, 0);
	let es = &*cx.es;
	cx.ui
		.windows
		.part_mut::<GraphicWindow>(field)
		.surface
		.set_font(es, main_font, None, None, None);
}

impl PlayerSetupComboBox {
	/// Its constructor (0x005814f0): its picker's, then its vtable.
	pub fn construct(cx: &mut UiCx<'_>, picker: ComboBoxRef) {
		ComboBox::construct(cx, picker);
		cx.ui.windows.pickers[picker].picker.vtable =
			civ3_base::vtable!(PLAYER_SETUP_COMBO_BOX_VTABLE);
	}

	/// Its destructor: its vtable, then its picker's.
	pub fn destruct(cx: &mut UiCx<'_>, picker: ComboBoxRef) {
		cx.ui.windows.pickers[picker].picker.vtable =
			civ3_base::vtable!(PLAYER_SETUP_COMBO_BOX_VTABLE);
		ComboBox::destruct(cx, picker);
	}
}

impl PlayerSetup {
	/// The screen's vtables, as its constructor and destructor write them.
	fn set_class(cx: &mut UiCx<'_>, id: WindowId) {
		cx.ui.windows.window_mut(id).vtable = civ3_base::vtable!(PLAYER_SETUP_VTABLE);
		cx.ui
			.windows
			.part_mut::<GraphicWindow>(id)
			.surface
			.buffer_vtable = BufferClass {
			vtable: civ3_base::vtable!(PLAYER_SETUP_SURFACE_VTABLE),
			owner_window: Some(id),
		};
	}

	/// Its sprites, in their declared order.
	fn sprites(&self) -> Vec<civ3_engine::flc::SpriteRef> {
		let mut all = vec![self.background.0, self.leader_frame.0];
		all.extend(self.description_box.map(|s| s.0));
		all.extend(self.custom_leader_buttons.map(|s| s.0));
		all
	}

	/// Its buttons, in their declared order.
	fn buttons(&self) -> [WindowId; 4] {
		[
			self.ok_button.id,
			self.back_button.id,
			self.description_button.id,
			self.limits_button.id,
		]
	}

	/// Its constructor: its form and its members (its leader's surface and
	/// head, its sprites, its four buttons, its hit map and its 32
	/// pickers), then no civilizations free yet.
	pub fn construct(cx: &mut UiCx<'_>, id: WindowId) {
		GraphicWindow::construct(cx, id);
		PlayerSetup::set_class(cx, id);
		let (leader_surface, sprites, buttons, hit_map, pickers) = {
			let s = setup(cx, id);
			(
				s.leader_surface.0,
				s.sprites(),
				s.buttons(),
				s.hit_map.0,
				s.pickers.map(|p| p.picker),
			)
		};
		let made = Buffer::new(cx);
		cx.es.surfaces[leader_surface] = made;
		let mut leader = setup(cx, id).leader.clone();
		leader.construct(cx);
		setup_mut(cx, id).leader = leader;
		for sprite in sprites {
			cx.es.sprites[sprite] = Sprite::new();
		}
		for button in buttons {
			FlatButton::construct(cx, button);
		}
		let made = Buffer::new(cx);
		cx.es.surfaces[hit_map] = made;
		for p in pickers {
			PlayerSetupComboBox::construct(cx, p);
		}
		setup_mut(cx, id).free_civs = None;
	}

	/// Its destructor: its members', the last first, and its form's.
	pub fn destruct(cx: &mut UiCx<'_>, id: WindowId) {
		PlayerSetup::set_class(cx, id);
		let (leader_surface, sprites, buttons, hit_map, pickers) = {
			let s = setup(cx, id);
			(
				s.leader_surface.0,
				s.sprites(),
				s.buttons(),
				s.hit_map.0,
				s.pickers.map(|p| p.picker),
			)
		};
		for p in pickers.into_iter().rev() {
			PlayerSetupComboBox::destruct(cx, p);
		}
		cx.with_surface(SurfaceAt::Engine(hit_map), |calls, s| s.destruct(calls));
		for button in buttons.into_iter().rev() {
			FlatButton::destruct(cx, button);
		}
		for sprite in sprites.into_iter().rev() {
			destruct_sprite(cx, sprite);
		}
		let mut leader = setup(cx, id).leader.clone();
		leader.destruct(cx);
		setup_mut(cx, id).leader = leader;
		cx.with_surface(SurfaceAt::Engine(leader_surface), |calls, s| {
			s.destruct(calls)
		});
		GraphicWindow::destruct(cx, id);
	}

	/// `void delete_instance(uint32_t)`, slot 0x0: its deleting
	/// destructor, its storage freed where `free`.
	pub fn delete_instance(cx: &mut UiCx<'_>, id: WindowId, free: bool) {
		PlayerSetup::destruct(cx, id);
		if free {
			cx.ui.windows.free(cx.es, id);
		}
	}

	/// `void delete_owned(uint32_t)`: the same from its surface's vtable's
	/// slot 3.
	pub fn delete_owned(cx: &mut UiCx<'_>, id: WindowId, free: bool) {
		PlayerSetup::delete_instance(cx, id, free);
	}

	/// The screen run (0x005816d0) for the players' civilizations `civs`
	/// (the second player's first) and the custom leader `leader`: its art
	/// for a new game's or a scenario's settings, opened and run with its
	/// leader animated (player_setup_animate); the scenario's players put
	/// in their places (PlayerSetup::process_opponents); then its choices kept
	/// in the game and the new game's settings, the leader copied back, and
	/// its art let go of: the player's civilization and whether it was
	/// accepted. The screen holds the caller's `civs` while
	/// it runs (the original keeps its address), and gives them back after
	/// placing the players.
	pub fn show(
		cx: &mut UiCx<'_>,
		id: WindowId,
		civs: &mut [i32],
		leader: &mut CustomLeaderInfo,
		new_game: u8,
	) -> (i32, bool) {
		cx.ui.player_setup_current = Some(id);
		let s = setup_mut(cx, id);
		s.civs = Some(civs.to_vec());
		s.custom_leader = leader.clone();
		PlayerSetup::init(cx, id, new_game);
		window_show(cx, id, 0);
		let s = setup(cx, id);
		for b in [
			s.back_button.id,
			s.ok_button.id,
			s.description_button.id,
			s.limits_button.id,
		] {
			dispatch::show(cx, b, 0);
		}
		close_popups(cx, false);
		dispatch::set_modal(cx, id, 0, Some(ModalPoll::PlayerSetupAnimate), None);
		PlayerSetup::process_opponents(cx, id);
		civs.copy_from_slice(
			setup(cx, id)
				.civs
				.as_ref()
				.expect("the run's players' civilizations"),
		);
		// The choices kept: the difficulty and the aggression, the limits (a
		// turn limit of 1 to 1000, 540 for none) and the victory conditions,
		// the defaults where they are 0, the rules (but 0x20000 in the new
		// game's) and the players' civilizations.
		let s = setup(cx, id);
		let (difficulty, aggression, turn_limit, victory, rules) =
			(s.difficulty, s.aggression, s.turn_limit, s.victory, s.rules);
		let or_else = |v: i32, fallback: i32| if v != 0 { v } else { fallback };
		let (game, settings) = (&mut cx.gs.game, &mut cx.gs.new_game);
		game.difficulty = difficulty;
		settings.difficulty = difficulty;
		game.aggression = aggression;
		settings.aggression = aggression;
		game.turn_limit = clamp_int(if turn_limit != 0 { turn_limit } else { 0x21c }, 1, 1000);
		game.victory_point_limit = or_else(victory[0], 50000);
		game.victory_conditions[0] = or_else(victory[1], 1);
		game.victory_conditions[1] = or_else(victory[2], 20000);
		game.victory_conditions[2] = or_else(victory[3], 100000);
		game.victory_conditions[3] = or_else(victory[4], 0x42);
		game.victory_conditions[4] = or_else(victory[5], 0x42);
		game.victory_conditions[5..11].copy_from_slice(&victory[6..12]);
		game.gold_for_capture = victory[12];
		game.flags = 0;
		game.flags = rules;
		settings.rules = rules & !0x20000;
		let count = civilization_count(cx);
		let s = setup_mut(cx, id);
		if s.civilization > count || s.civilization <= 0 {
			s.civilization = count;
		}
		let civilization = s.civilization;
		cx.gs.new_game.factions[0] = setup(cx, id).civilization;
		let mut k = 1;
		while k < map_civs(cx).min(civilization_count(cx) - 1) {
			cx.gs.new_game.factions[k as usize] = civs[(k - 1) as usize];
			k += 1;
		}
		*leader = setup(cx, id).custom_leader.clone();
		// Its art let go of.
		let s = setup_mut(cx, id);
		s.free_civs = None;
		s.fixed_players = 0;
		let hit_map = s.hit_map.0;
		cx.with_surface(SurfaceAt::Engine(hit_map), |calls, s| {
			s.close(calls.es());
		});
		let s = setup(cx, id);
		let (frame, boxes, background) = (s.leader_frame.0, s.description_box, s.background.0);
		release_sprite(cx, frame);
		for b in boxes {
			release_sprite(cx, b.0);
		}
		if setup(cx, id).civilization != civilization_count(cx) {
			let mut art = setup(cx, id).leader.clone();
			art.unload_flics(cx);
			setup_mut(cx, id).leader = art;
		}
		release_sprite(cx, background);
		GraphicWindow::close(cx, id);
		cx.ui.player_setup_current = None;
		(civilization, setup(cx, id).result == 0)
	}

	/// The other players moved up over the gaps the screen left among them,
	/// the scenario's players swapped with them; and in a scenario of
	/// several human leaders, a random civilization made one of theirs and
	/// the scenario's leaders put in the screen's order (0x00584a50).
	pub fn process_opponents(cx: &mut UiCx<'_>, id: WindowId) {
		// The players moved up over the gaps: the first gap from the front
		// takes the last player from the back, which the scenario swaps too
		// (its players by their numbers, the human leader's skipped).
		let shown = |cx: &UiCx<'_>| map_civs(cx).min(civilization_count(cx) - 1);
		let mut first = 0;
		let mut last = shown(cx) - 2;
		while first < last {
			if civ_of(cx, id, first) != 0 {
				while first < shown(cx) - 1 && civ_of(cx, id, first) != 0 {
					first += 1;
				}
			}
			while civ_of(cx, id, last) == 0 && last > 0 {
				last -= 1;
			}
			if civ_of(cx, id, first) == 0 && civ_of(cx, id, last) != 0 {
				if last <= first {
					break;
				}
				let moved = civ_of(cx, id, last);
				set_civ_of(cx, id, first, moved);
				set_civ_of(cx, id, last, 0);
				let (mut a, mut b) = (first + 1, last + 1);
				if has_human_leader(cx) {
					let human = cx.gs.scenario.first_human_player;
					if first < human {
						a = first;
					}
					if last < human {
						b = last;
					}
				}
				cx.gs.scenario.swap_players(a, b);
			}
		}
		if !has_human_leader(cx) {
			return;
		}
		let humans = |cx: &UiCx<'_>| {
			let mut n = 0;
			for k in 0..cx.gs.scenario.leader_count {
				if leader_at(cx, k).is_some_and(|l| l.human != 0) {
					n += 1;
				}
			}
			n
		};
		if humans(cx) <= 1 {
			return;
		}
		// A random civilization: one of the human leaders', drawn, where any
		// is.
		if setup(cx, id).civilization == civilization_count(cx) {
			let n = humans(cx) as u32 & 0xffff;
			let mut pick = 0u32;
			if n != 0 {
				pick = ((cx.es.rand.rand() as i32) % (n as i32)) as u32 & 0xffff;
			}
			let mut k = 0;
			while k < cx.gs.scenario.leader_count && pick as i32 > 0 {
				if let Some(l) = leader_at(cx, k).filter(|l| l.human != 0) {
					let civ = l.civ;
					pick -= 1;
					setup_mut(cx, id).civilization = civ;
				}
				k += 1;
			}
		}
		// The leader of the player's civilization made the first, and the
		// others' civilizations theirs.
		let chosen = setup(cx, id).civilization;
		if leader_at(cx, 0).is_some_and(|l| l.civ == chosen) {
			return;
		}
		for k in 1..cx.gs.scenario.leader_count {
			if leader_at(cx, k).is_some_and(|l| l.civ == chosen) {
				cx.gs.scenario.swap_players(0, k);
				break;
			}
		}
		for k in 1..cx.gs.scenario.leader_count {
			let Some(civ) = leader_at(cx, k).map(|l| l.civ) else {
				continue;
			};
			// An unassigned leader keeps the screen's choice unless the
			// swap just gave that civilization to the human player.
			let civ = match civ {
				LeaderInfo::DEFAULT_CIV if civ_of(cx, id, k - 1) != chosen => continue,
				LeaderInfo::DEFAULT_CIV | -2 => civilization_count(cx),
				fixed => fixed,
			};
			set_civ_of(cx, id, k - 1, civ);
		}
	}

	/// The other players' civilizations where they are none chosen (-1):
	/// the new game's (the last game's actual ones, `new_game`), or the
	/// random one where that is not playable or taken already, or none
	/// past the seventh player without the setup's map of more than eight
	/// (0x00582e50).
	pub fn init_opponents(cx: &mut UiCx<'_>, id: WindowId, new_game: u8) {
		let count = civilization_count(cx);
		let civilization = setup(cx, id).civilization;
		let mut taken = if civilization != count && civilization != 0 {
			cx.gs.civ_bit(civilization)
		} else {
			0
		};
		for k in 0..players(cx) {
			if civ_of(cx, id, k) != -1 {
				continue;
			}
			let settings = &cx.gs.new_game;
			let v = if new_game != 0 {
				settings.final_civs[(1 + k as u32) as usize]
			} else {
				settings.factions[(1 + k as u32) as usize]
			};
			let count = civilization_count(cx);
			if v == 0 || v == count {
				set_civ_of(cx, id, k, v);
			} else if v >= 0 && v <= count && playable(cx, v) && taken & cx.gs.civ_bit(v) == 0 {
				set_civ_of(cx, id, k, v);
				let c = civ_of(cx, id, k);
				if c != civilization_count(cx) && c != 0 {
					taken |= cx.gs.civ_bit(c);
				}
			} else if k >= 7 && !Game::is_mod(cx.gs, 2) {
				set_civ_of(cx, id, k, 0);
			} else {
				set_civ_of(cx, id, k, civilization_count(cx));
			}
		}
	}

	/// The civilizations a player may take (0x00585710): all but those of
	/// the scenario's leaders that are not the human's; the player's random
	/// where its own is not one, or not playable.
	pub fn make_civ_list(cx: &mut UiCx<'_>, id: WindowId) {
		let n = (civilization_count(cx) + 1) as u32;
		setup_mut(cx, id).free_civs = Some(vec![1; n as usize]);
		for k in 0..cx.gs.scenario.leader_count {
			let Some((human, civ)) = leader_at(cx, k).map(|l| (l.human, l.civ)) else {
				continue;
			};
			if human == 0 && civ > -1 {
				// A leader's civilization past the scenario's (its list's last
				// is random) writes past the list in the original.
				if let Some(free) = setup_mut(cx, id)
					.free_civs
					.as_mut()
					.and_then(|list| list.get_mut(civ as usize))
				{
					*free = 0;
				}
			}
		}
		let civ = setup(cx, id).civilization;
		let free = |cx: &UiCx<'_>| {
			setup(cx, id)
				.free_civs
				.as_ref()
				.and_then(|list| list.get(civ as u32 as usize).copied())
		};
		let kept = (civ == civilization_count(cx) || playable(cx, civ))
			&& !(has_human_leader(cx) && free(cx).is_some_and(|f| f == 0));
		if !kept {
			setup_mut(cx, id).civilization = civilization_count(cx);
		}
	}

	/// The other players' civilizations as the scenario's leaders fix them
	/// (0x005857e0), the human's skipped: their own, random (-2) or, where
	/// the leader has none (-3), the screen's where it is playable and no
	/// leader's. A player past the scenario's leaders is taken as one whose
	/// leader has none.
	pub fn count_civs(cx: &mut UiCx<'_>, id: WindowId) {
		let mut leaders_civs = 0u64;
		for k in 0..cx.gs.scenario.leader_count {
			if let Some(v) = leader_at(cx, k).map(|l| l.civ)
				&& v > -1
			{
				leaders_civs |= cx.gs.civ_bit(v);
			}
		}
		for k in 0..players(cx) {
			let human = cx.gs.scenario.first_human_player;
			let v = leader_at(cx, if k < human { k } else { k + 1 }).map_or(-3, |l| l.civ);
			if v == -3 {
				let own = civ_of(cx, id, k);
				if own == 0 || leaders_civs & cx.gs.civ_bit(own) != 0 || !playable(cx, own) {
					set_civ_of(cx, id, k, civilization_count(cx));
				}
				continue;
			}
			let civ = if v == -2 { civilization_count(cx) } else { v };
			set_civ_of(cx, id, k, civ);
			setup_mut(cx, id).fixed_players |= bit(k);
		}
	}

	/// The rules (the new game's, or the scenario's where it has its own)
	/// and the victory conditions, the scenario's (0x005858d0).
	pub fn setup_scenario_game_rules(cx: &mut UiCx<'_>, id: WindowId) {
		let rules_of = &cx.gs.scenario.game_setup;
		let settings = cx.gs.new_game.rules;
		let rules = if rules_of.default_victory_conditions != 0 && rules_of.use_default_rules != 0 {
			settings & !0x20000
		} else {
			let low = (if rules_of.default_victory_conditions != 0 {
				settings
			} else {
				rules_of.rules
			}) & 0x1001f;
			((if rules_of.use_default_rules != 0 {
				cx.gs.new_game.rules
			} else {
				rules_of.rules
			}) & 0x6ffe0)
				| low
		};
		let victory = [
			rules_of.victory_point_limit,
			rules_of.city_elimination_count,
			rules_of.one_city_culture_win_limit,
			rules_of.all_cities_culture_win_limit,
			rules_of.domination_terrain_percent,
			rules_of.domination_population_percent,
			rules_of.wonder_vp,
			rules_of.defeating_unit_vp,
			rules_of.advancement_vp,
			rules_of.city_conquest_vp,
			rules_of.victory_location_vp,
			rules_of.capture_special_unit_vp,
			rules_of.gold_for_capture,
		];
		let setup = setup_mut(cx, id);
		setup.rules = rules;
		setup.victory = victory;
	}

	/// The other players' pickers made, in columns of up to eight, each
	/// with its civilization, random and none (0x00582f80); those the
	/// scenario fixes disabled.
	pub fn init_opponent_combo_boxes(cx: &mut UiCx<'_>, id: WindowId) {
		let n = players(cx);
		if n > 0 {
			// Columns of up to eight, each as wide as 0x111 shares out, its
			// rows as high as 0x140 shares out.
			let columns = (n - 1) / 8 + 1;
			let per_column = (n - 1) / columns + 1;
			let (width, row) = (0x111 / columns, 0x140 / per_column);
			for k in 0..n {
				let p = picker(cx, id, k);
				let x = k / per_column * width + 0x295;
				let y = k % per_column * row + 0x77;
				let add = |cx: &mut UiCx<'_>, text: Option<Vec<u8>>, value: i32| {
					ComboBox::add_item(cx, p, text.as_deref(), value);
				};
				let none = |cx: &mut UiCx<'_>| {
					let text = label(cx, 0x354);
					add(cx, text, 0);
				};
				let random = |cx: &mut UiCx<'_>| {
					let text = label(cx, 0x884);
					let count = civilization_count(cx);
					add(cx, text, count);
				};
				let v = civ_of(cx, id, k);
				// Its own civilization first (none, random or its name), then
				// random and none.
				if v == 0 {
					none(cx);
					random(cx);
				} else if v == civilization_count(cx) {
					random(cx);
					none(cx);
				} else {
					// Its name and random, or random alone past the scenario's.
					if v < civilization_count(cx) {
						let name = civ_name(cx, v);
						add(cx, Some(name), v);
					}
					random(cx);
				}
				let own = picker_fields_mut(cx, p);
				own.width = width;
				own.player = k;
				own.screen = Some(id);
				own.x = x;
				own.y = y;
				own.height = 100;
				ComboBox::init(cx, p, x, y, width, 100, Some(id), 0);
				// The drop list's row area, by its vbtable's third entry.
				picker_fonts(cx, p);
				ComboBox::show(cx, p);
				if has_human_leader(cx) && setup(cx, id).fixed_players & bit(k) != 0 {
					ComboBox::enable(cx, p, 0);
					ComboBox::hide(cx, p);
				}
			}
		}
		setup_mut(cx, id).open_picker = -1;
	}
}

/// (0x00585280, cdecl) The idle work of the player setup's run, its modal
/// loop's poll: the current screen's leader drawn on and put on the screen
/// (but for random), the messages pumped and the screen presented. It
/// returns 1.
pub fn player_setup_animate(cx: &mut UiCx<'_>) -> u32 {
	let id = cx
		.ui
		.player_setup_current
		.expect("the player setup animates while it runs");
	let (since, surface) = {
		let s = setup(cx, id);
		(s.leader_time, s.leader_surface.0)
	};
	let mut leader = setup(cx, id).leader.clone();
	let time = leader.animate_head(cx, since, SurfaceAt::Engine(surface));
	let s = setup_mut(cx, id);
	s.leader = leader;
	s.leader_time = time;
	if setup(cx, id).civilization != civilization_count(cx) {
		cx.with_surfaces(
			SurfaceAt::Engine(surface),
			SurfaceAt::Form(id),
			|calls, from, to| {
				from.draw(calls.es(), Some(to), 0x19e, 0x19);
			},
		);
		if let Some(phone) = &mut cx.ui.phone {
			phone.setup.waiting_for_portrait = false;
		}
	}
	do_all_tasks(cx);
	dispatch::update(cx, id);
	1
}

#[test]
fn scenario_opponents_keep_setup_choices() {
	use civ3_engine::state::EngineState;
	use civ3_game::state::GameState;

	use crate::state::InterfaceState;

	let mut es = Box::new(EngineState::new());
	let mut gs = GameState::new(&mut es);
	let mut ui = Box::new(InterfaceState::new(&mut es));
	let cx = &mut UiCx::new(&mut gs, &mut es, &mut ui);
	let id = cx.ui.windows.make::<PlayerSetup>(cx.es).id;
	let scenario = &mut cx.gs.scenario;
	scenario.civilization_count = 32;
	scenario.map.civ_count = 4;
	scenario.first_human_player = 0;
	scenario.resize_leaders(4);
	for leader in scenario.leaders.as_mut().unwrap() {
		leader.human = 1;
	}
	let random = civilization_count(cx);
	let mut rivals = vec![-1; 32];
	rivals[..3].copy_from_slice(&[random, 3, random]);
	// With four human slots, seed 3 draws zero and leaves Random on the screen.
	for chosen in [2, random] {
		cx.es.rand.srand(3);
		let screen = setup_mut(cx, id);
		screen.civilization = chosen;
		screen.civs = Some(rivals.clone());
		PlayerSetup::process_opponents(cx, id);
		assert_eq!(setup(cx, id).civilization, chosen);
		assert_eq!(setup(cx, id).civs.as_ref().unwrap(), &rivals);
	}

	// Taking a fixed civilization moves the unassigned first leader into
	// its old slot. That slot can no longer keep the player's civilization.
	let leaders = cx.gs.scenario.leaders.as_mut().unwrap();
	leaders[1].civ = 2;
	leaders[2].civ = -2;
	leaders[3].civ = 4;
	setup_mut(cx, id).civilization = 2;
	PlayerSetup::count_civs(cx, id);
	PlayerSetup::process_opponents(cx, id);
	assert_eq!(leader_at(cx, 0).unwrap().civ, 2);
	assert_eq!(
		setup(cx, id).civs.as_ref().unwrap()[..3],
		[random, random, 4]
	);
}
