//! The player setup screen's input, its custom leader's and limits' popups
//! and its pickers' slots (`crate::player_setup`).

use civ3_base::FixedString;
use civ3_base::crt::strings::{read_decimal, write_decimal};
use civ3_base::literals::source::STR_ZERO;
use civ3_base::text::cstr;
use civ3_base::x86::bit;
use civ3_engine::graphics::snippets::{text_param_int, text_param_string};
use civ3_engine::pcx::BufferOwner;
use civ3_engine::regions::WindowId;
use civ3_game::audio_policy::play_civ_sound;
use civ3_game::state::scenario;

use crate::art_loader::draw_sprite;
use crate::civilopedia::Civilopedia;
use crate::dispatch;
use crate::edit_group::EditGroupState;
use crate::engine::form::SurfaceAt;
use crate::engine::window::window_helpers::surface_height;
use crate::list_box::{ListBox, ListBoxBase};
use crate::main::main_screen::frame_popup;
use crate::picker::{ComboBox, ComboBoxRef};
use crate::player_setup::{PlayerSetup, PlayerSetupComboBox};
use crate::popup::popup::popup_form;
use crate::popup::{BasePopup, Dialogs};
use crate::screens::player_setup::{
	civ_name, civ_of, civilization_count, difficulty_count, has_human_leader, label, leader_at,
	picker, picker_fields, picker_fonts, players, set_civ_of, setup, setup_mut,
};
use crate::screens::player_setup_draw::{CHANGE_PAGE, player_setup_all_rules};
use crate::source_literals::*;
use crate::state::UiCx;

mod source_literals {
	pub const STR_END_GAME_LIMITS: &[u8] = b"END_GAME_LIMITS";
	pub const STR_END_GAME_LIMITS_SCENARIO: &[u8] = b"END_GAME_LIMITS_SCENARIO";
}
use source_literals::*;

// The sounds of a choice, of a rule's check box, of the Civilopedia and the
// custom leader, of a picker opened, and of the screen's acceptance and
// cancelling.
const SOUND_CHOICE: u32 = 0x1b;
const SOUND_RULE: u32 = 0xd;
const SOUND_PEDIA: u32 = 0x1a;
const SOUND_PICKER: u32 = 0x27;
const SOUND_ACCEPT: u32 = 0;
const SOUND_CANCEL: u32 = 1;
const KEY_RETURN: i32 = 0xd;
const KEY_ESCAPE: i32 = 0x1b;
// The Civilopedia's kinds of a civilization's page and of the
// civilizations' (whose first entry is the second argument, 1).
const PEDIA_CIVILIZATION: i32 = 0xc;
const PEDIA_CIVILIZATIONS: i32 = 0xd;

fn sound(cx: &mut UiCx<'_>, s: u32) {
	play_civ_sound(&mut cx.rules(), s);
}

fn refresh(cx: &mut UiCx<'_>, id: WindowId) {
	dispatch::redraw(cx, id);
}

fn finish(cx: &mut UiCx<'_>, id: WindowId, result: i32, s: u32) {
	setup_mut(cx, id).result = result;
	sound(cx, s);
	dispatch::hide(cx, id);
}

fn spot_at(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) -> i32 {
	let map = setup(cx, id).hit_map.0;
	cx.with_surface(SurfaceAt::Engine(map), |calls, s| {
		s.get_pixel(calls.es(), x as u32, y as u32)
	}) as i32
}

/// The open picker closed and set back to its player's civilization.
fn close_open_picker(cx: &mut UiCx<'_>, screen: WindowId) {
	let open = setup(cx, screen).open_picker;
	if open == -1 {
		return;
	}
	let p = picker(cx, screen, open);
	ComboBox::hide_list_box(cx, p);
	let p = picker(cx, screen, setup(cx, screen).open_picker);
	ComboBox::show(cx, p);
	let k = setup(cx, screen).open_picker;
	let civ = civ_of(cx, screen, k);
	let p = picker(cx, screen, k);
	ComboBox::set_selected_id(cx, p, civ);
	setup_mut(cx, screen).open_picker = -1;
}

/// A civilization's Civilopedia page, the civilizations' where it is
/// random.
fn show_civilization(cx: &mut UiCx<'_>, civ: i32) {
	let pedia = cx.ui.civilopedia.id;
	let link = if civ < civilization_count(cx) {
		Civilopedia::entry_index(cx.ui, pedia, civ, PEDIA_CIVILIZATION)
	} else {
		Civilopedia::entry_index(cx.ui, pedia, 1, PEDIA_CIVILIZATIONS)
	};
	Civilopedia::view_entry(cx, pedia, link, true);
}

/// Restore the same marker as the custom leader defaults when clearing the names.
fn clear_custom_leader(cx: &mut UiCx<'_>, id: WindowId) {
	let setup = &mut setup_mut(cx, id).custom_leader;
	setup.adjective.data_mut()[0] = 0;
	setup.formal_name.data_mut()[0] = 0;
	setup.leader_name.data_mut()[0] = 0;
	setup.noun.data_mut()[0] = 0;
	setup.leader_title.data_mut()[0] = 0;
	setup.gender = 0;
	setup.custom_leader_marker = 1;
}

fn select(cx: &mut UiCx<'_>, id: WindowId, k: i32, civ: i32) {
	let p = picker(cx, id, k);
	ComboBox::set_selected_id(cx, p, civ);
}

/// Whether the scenario fixes other player `k`.
pub(crate) fn fixed(cx: &UiCx<'_>, id: WindowId, k: i32) -> bool {
	has_human_leader(cx) && setup(cx, id).fixed_players & bit(k) != 0
}

impl PlayerSetup {
	/// The mouse's move over its spots (slot 0x6c): the spot under it, its
	/// sound where it is one, and the screen redrawn where it changed.
	pub fn r#move(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) {
		let before = setup(cx, id).hovered;
		let spot = spot_at(cx, id, x, y);
		let s = setup_mut(cx, id);
		s.hovered = spot;
		if spot == 0xff {
			s.hovered = -1;
		}
		if s.hovered == before {
			return;
		}
		refresh(cx, id);
	}

	/// A left click on a spot (slot 0x74): a civilization, the custom
	/// leader, a difficulty, a rule, all of them, all random or an
	/// aggression.
	pub fn left_up(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) {
		let spot = spot_at(cx, id, x, y);
		Self::select_spot(cx, id, spot);
	}

	pub(crate) fn select_spot(cx: &mut UiCx<'_>, id: WindowId, spot: i32) {
		setup_mut(cx, id).hovered = spot;
		close_open_picker(cx, id);
		let spot = setup(cx, id).hovered;
		let count = civilization_count(cx);
		let num_difficulties = difficulty_count(cx);
		if spot == CHANGE_PAGE {
			sound(cx, SOUND_CHOICE);
			setup_mut(cx, id).civilization_page ^= 1;
			return refresh(cx, id);
		}
		if spot <= count {
			// A civilization: its leader shown (but for random), and the
			// other players that had it made random but those the scenario
			// fixes.
			if spot == setup(cx, id).civilization {
				return refresh(cx, id);
			}
			sound(cx, SOUND_CHOICE);
			let human = cx.gs.scenario.first_human_player;
			if !has_human_leader(cx) || leader_at(cx, human).is_none_or(|l| l.custom_civ_data == 0)
			{
				clear_custom_leader(cx, id);
			}
			let before = setup(cx, id).civilization;
			let hovered = setup(cx, id).hovered;
			setup_mut(cx, id).civilization = hovered;
			let civilization = setup(cx, id).civilization;
			if civilization >= civilization_count(cx) {
				return refresh(cx, id);
			}
			if civilization != before {
				setup_mut(cx, id).leader_time = civ3_core::timer::milliseconds();
				let (era, mood) = (
					cx.ui.player_setup_leader_era,
					cx.ui.player_setup_leader_mood,
				);
				let mut art = setup(cx, id).leader.clone();
				art.init(cx, civilization, true, era);
				art.reset();
				art.set_happy_percent(mood);
				setup_mut(cx, id).leader = art;
			}
			let mut fixed_count = 0;
			for k in 0..players(cx) {
				if fixed(cx, id, k) {
					fixed_count += 1;
				}
			}
			if fixed_count >= players(cx) {
				return refresh(cx, id);
			}
			for k in 0..players(cx) {
				let civ = setup(cx, id).civilization;
				if civ == civilization_count(cx) || civ == 0 || civ_of(cx, id, k) != civ {
					continue;
				}
				let random = civilization_count(cx);
				set_civ_of(cx, id, k, random);
				select(cx, id, k, random);
			}
		} else if spot == count + 1 {
			PlayerSetup::set_custom_leader(cx, id);
			sound(cx, SOUND_CHOICE);
		} else if spot < num_difficulties + count + 2 {
			sound(cx, SOUND_CHOICE);
			let hovered = setup(cx, id).hovered;
			setup_mut(cx, id).difficulty = hovered - civilization_count(cx) - 2;
		} else if spot < num_difficulties + count + 0x14 {
			// A rule's check box, its bit toggled.
			sound(cx, SOUND_RULE);
			let k = setup(cx, id).hovered - difficulty_count(cx) - civilization_count(cx) - 2;
			let rule = PLAYER_SETUP_RULE_BITS[k as usize] as u32;
			let s = setup_mut(cx, id);
			s.rules = if s.rules & rule != 0 {
				s.rules & !rule
			} else {
				s.rules | rule
			};
			s.hovered = -1;
		} else if spot == num_difficulties + count + 0x14 {
			sound(cx, SOUND_CHOICE);
			setup_mut(cx, id).rules = player_setup_all_rules();
		} else if spot == num_difficulties + count + 0x15 {
			// All random: every other player but those the scenario fixes.
			for k in 0..players(cx) {
				if fixed(cx, id, k) {
					continue;
				}
				let random = civilization_count(cx);
				set_civ_of(cx, id, k, random);
				select(cx, id, k, random);
			}
		} else if spot < num_difficulties + count + 0x1b {
			sound(cx, SOUND_CHOICE);
			let hovered = setup(cx, id).hovered;
			setup_mut(cx, id).aggression =
				hovered - difficulty_count(cx) - civilization_count(cx) - 0x16;
		} else {
			setup_mut(cx, id).hovered = -1;
		}
		refresh(cx, id);
	}

	/// A right click (slot 0x80): the Civilopedia's page of the
	/// civilization under it.
	pub fn right_click(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) {
		let spot = spot_at(cx, id, x, y);
		setup_mut(cx, id).hovered = spot;
		close_open_picker(cx, id);
		let spot = setup(cx, id).hovered;
		if spot <= civilization_count(cx) {
			show_civilization(cx, spot);
		}
	}

	/// Return and Escape (slot 0x8c): the screen accepted or cancelled; 1.
	pub fn on_key(cx: &mut UiCx<'_>, id: WindowId, key: i32) -> u32 {
		if key == KEY_RETURN {
			finish(cx, id, 0, SOUND_ACCEPT);
		} else if key == KEY_ESCAPE {
			finish(cx, id, -1, SOUND_CANCEL);
		}
		1
	}

	/// Its buttons (slot 0xd4): Continue (0), Back (-1), Description (1),
	/// the Civilopedia's page of the chosen civilization, and Game Limits
	/// (2), the limits' popup and each limit's entry.
	pub fn command(cx: &mut UiCx<'_>, id: WindowId, button: i32) {
		match button {
			-1 => finish(cx, id, -1, SOUND_CANCEL),
			0 => finish(cx, id, 0, SOUND_ACCEPT),
			1 => {
				let civ = setup(cx, id).civilization;
				show_civilization(cx, civ);
				sound(cx, SOUND_PEDIA);
			}
			2 => limits(cx, id),
			_ => {}
		}
	}

	/// The custom leader's names and gender in the game's popup, from the
	/// chosen civilization's where it has none (0x00584c70). The five
	/// names' texts, which the popup's fields start from, are its locals.
	pub fn set_custom_leader(cx: &mut UiCx<'_>, id: WindowId) {
		let mut name_at = FixedString::<32>::new();
		let mut title_at = FixedString::<24>::new();
		let mut formal_at = FixedString::<40>::new();
		let mut noun_at = FixedString::<40>::new();
		let mut adjective_at = FixedString::<40>::new();
		let popup = popup_form(cx);
		let count = civilization_count(cx);
		let pressed = setup(cx, id).custom_leader_buttons[2].0;
		draw_sprite(cx, pressed, SurfaceAt::Form(id), 0x1a0, 0x11b, None);
		PlayerSetup::write_leader_info(cx, id, count);
		sound(cx, SOUND_PEDIA);
		let script = cx.ui.script_path.view().to_vec();
		let gender;
		loop {
			dispatch::start_popup(
				cx,
				popup,
				&script,
				STR_CUSTOMNAMES,
				-1,
				None,
				BasePopup::CANCEL | 0x4,
				None,
			);
			// Each name the custom leader's, else (but for random) the
			// civilization's.
			let l = setup(cx, id).custom_leader.clone();
			let civilization = setup(cx, id).civilization;
			let g = if civilization != civilization_count(cx) {
				let empty = |own: &[u8]| own.first().is_none_or(|&b| b == 0);
				// The civilization's getters, of which those but the
				// adjective's set the text's gender and plurality, only for
				// the names the custom leader has none of.
				let adjective = if empty(l.adjective.data()) {
					scenario::civilization(cx.gs, civilization)
						.adjective()
						.to_vec()
				} else {
					l.adjective.view().to_vec()
				};
				adjective_at.assign(cstr::view(&adjective));
				let formal = if empty(l.formal_name.data()) {
					scenario::civilization(cx.gs, civilization)
						.name(cx.es)
						.to_vec()
				} else {
					l.formal_name.view().to_vec()
				};
				formal_at.assign(cstr::view(&formal));
				let name = if empty(l.leader_name.data()) {
					scenario::civilization(cx.gs, civilization)
						.leader_name_text(cx.es)
						.to_vec()
				} else {
					l.leader_name.view().to_vec()
				};
				name_at.assign(cstr::view(&name));
				let noun = if empty(l.noun.data()) {
					scenario::civilization(cx.gs, civilization)
						.noun(cx.es)
						.to_vec()
				} else {
					l.noun.view().to_vec()
				};
				noun_at.assign(cstr::view(&noun));
				let title = if empty(l.leader_title.data()) {
					scenario::civilization(cx.gs, civilization)
						.leader_title_text(cx.es)
						.to_vec()
				} else {
					l.leader_title.view().to_vec()
				};
				title_at.assign(cstr::view(&title));
				if !empty(l.leader_name.data()) {
					l.gender
				} else {
					scenario::civilization(cx.gs, civilization).leader_gender
				}
			} else {
				adjective_at.assign(l.adjective.view());
				formal_at.assign(l.formal_name.view());
				name_at.assign(l.leader_name.view());
				noun_at.assign(l.noun.view());
				title_at.assign(l.leader_title.view());
				l.gender
			};
			let choices = BasePopup::choices(cx, popup);
			let field = |cx: &mut UiCx<'_>, label_at: u32, text: &[u8], size: u32| {
				let caption = label(cx, label_at);
				EditGroupState::add_edit(cx, choices, caption.as_deref(), Some(text), size);
			};
			field(cx, 0x388, name_at.view(), 0x14);
			field(cx, 0x38c, formal_at.view(), 0x14);
			field(cx, 0x390, noun_at.view(), 0x14);
			field(cx, 0x394, adjective_at.view(), 0xf);
			field(cx, 0x3ec, title_at.view(), 0x17);
			if BasePopup::exec(cx, popup, 0, None) < 0 {
				return;
			}
			// [guess] The script's reset button, which clears the names and
			// asks again.
			if cx.ui.windows.part::<BasePopup>(popup).answer_button == 0 {
				gender = g;
				break;
			}
			clear_custom_leader(cx, id);
		}
		// The names the player changed taken; a new leader's name asks for
		// its gender too.
		// What entered field `k` changed of what it showed.
		let changed = |cx: &UiCx<'_>, shown: &[u8], k: usize| {
			let text = cx.es.entered_text[k].view().to_vec();
			(shown != text.as_slice()).then_some(text)
		};
		let renamed = match changed(cx, name_at.view(), 0) {
			Some(text) => {
				setup_mut(cx, id).custom_leader.leader_name.assign(&text);
				true
			}
			None => false,
		};
		if let Some(text) = changed(cx, formal_at.view(), 1) {
			setup_mut(cx, id).custom_leader.formal_name.assign(&text);
		}
		if let Some(text) = changed(cx, noun_at.view(), 2) {
			setup_mut(cx, id).custom_leader.noun.assign(&text);
		}
		if let Some(text) = changed(cx, adjective_at.view(), 3) {
			setup_mut(cx, id).custom_leader.adjective.assign(&text);
		}
		if let Some(text) = changed(cx, title_at.view(), 4) {
			setup_mut(cx, id).custom_leader.leader_title.assign(&text);
		}
		if !renamed {
			return;
		}
		let name = setup(cx, id).custom_leader.leader_name.view().to_vec();
		text_param_string(cx.es, 0, &name, -1, -1);
		dispatch::start_popup(cx, popup, &script, STR_CUSTOMGENDER, -1, None, 0, None);
		let choices = BasePopup::choices(cx, popup);
		let female = label(cx, 0x41c);
		Dialogs::add_choice(cx, choices, female.as_deref(), 0);
		let male = label(cx, 0x420);
		Dialogs::add_choice(cx, choices, male.as_deref(), 1);
		cx.ui.windows.part_mut::<BasePopup>(popup).preset = gender;
		let chosen = BasePopup::exec(cx, popup, 0, None);
		setup_mut(cx, id).custom_leader.gender = chosen;
	}
}

/// A limit of the popup's: its key in the script, its entry's label, and
/// the least and most it takes.
struct Limit {
	key: &'static [u8],
	label: u32,
	least: i32,
	most: i32,
}

/// The turn limit (0) or a victory condition (from 1), in the order of the
/// popup's parameters and choices.
fn value(cx: &UiCx<'_>, id: WindowId, k: i32) -> i32 {
	let s = setup(cx, id);
	if k == 0 {
		s.turn_limit
	} else {
		s.victory[(k - 1) as usize]
	}
}

fn set_value(cx: &mut UiCx<'_>, id: WindowId, k: i32, v: i32) {
	let setup = setup_mut(cx, id);
	if k == 0 {
		setup.turn_limit = v;
	} else {
		setup.victory[(k - 1) as usize] = v;
	}
}

/// The Game Limits' popup, its limits' parameters, and each limit chosen's
/// entry until the popup is left: the limit taken where the entry gives a
/// number, held to its least and most. Its frame: the limit's key and its
/// entry's label, and the popup of a limit's entry (a game popup).
fn limits(cx: &mut UiCx<'_>, id: WindowId) {
	let mut limit_key_at = FixedString::<0x104>::new();
	let mut limit_label_at = FixedString::<0x104>::new();
	frame_popup(cx, |cx, entry| {
		let form = popup_form(cx);
		let mut choice = i32::from(cx.gs.scenario.game_setup.use_time_limit != 0);
		let table = [
			Limit {
				key: STR_LIMIT_TURN,
				label: 0x758,
				least: 1,
				most: 1000,
			},
			Limit {
				key: STR_LIMIT_VP,
				label: 0x74c,
				least: 1000,
				most: 1000000,
			},
			Limit {
				key: STR_LIMIT_ELIM,
				label: 0xca0,
				least: 1,
				most: 10,
			},
			Limit {
				key: STR_LIMIT_CITY,
				label: 0xca4,
				least: 2000,
				most: 50000,
			},
			Limit {
				key: STR_LIMIT_CIV,
				label: 0xca8,
				least: 5000,
				most: 500000,
			},
			Limit {
				key: STR_LIMIT_DOMT,
				label: 0xcac,
				least: 15,
				most: 100,
			},
			Limit {
				key: STR_LIMIT_DOMP,
				label: 0xcb0,
				least: 15,
				most: 100,
			},
			Limit {
				key: STR_LIMIT_WONDER,
				label: 0xcb4,
				least: 0,
				most: 100,
			},
			Limit {
				key: STR_LIMIT_KILLS,
				label: 0xcb8,
				least: 0,
				most: 100,
			},
			Limit {
				key: STR_LIMIT_ADVANCE,
				label: 0xcbc,
				least: 0,
				most: 100,
			},
			Limit {
				key: STR_LIMIT_CONQUEST,
				label: 0xcc0,
				least: 0,
				most: 1000,
			},
			Limit {
				key: STR_LIMIT_VPLOC,
				label: 0xcc4,
				least: 0,
				most: 100,
			},
			Limit {
				key: STR_LIMIT_VPCAP,
				label: 0xcc8,
				least: 0,
				most: 10000,
			},
			Limit {
				key: STR_LIMIT_GOLDCAP,
				label: 0xccc,
				least: 0,
				most: 10000,
			},
		];
		let defaults = |cx: &UiCx<'_>| {
			let setup = &cx.gs.scenario.game_setup;
			setup.default_victory_conditions != 0 && setup.use_default_rules != 0
		};
		let script = cx.ui.script_path.view().to_vec();
		loop {
			for k in 0..14 {
				let v = value(cx, id, k);
				text_param_int(cx.es, k as u32, v);
			}
			let key = if defaults(cx) {
				STR_END_GAME_LIMITS
			} else {
				STR_END_GAME_LIMITS_SCENARIO
			};
			dispatch::start_popup(cx, form, &script, key, -1, None, BasePopup::CANCEL, None);
			cx.ui.windows.part_mut::<BasePopup>(form).preset = choice;
			let picked = BasePopup::exec(cx, form, 0, None);
			if !defaults(cx) || picked as u32 > 0xd {
				break;
			}
			let limit = &table[picked as usize];
			limit_key_at.assign(limit.key);
			let caption = label(cx, limit.label).unwrap_or_default();
			limit_label_at.assign(cstr::view(&caption));
			dispatch::start_popup(
				cx,
				entry,
				&script,
				limit_key_at.view(),
				-1,
				None,
				BasePopup::CANCEL | 0x4,
				None,
			);
			choice = picked;
			cx.es.temp_str.data_mut()[0] = 0;
			let v = value(cx, id, picked);
			write_decimal(cx.es.temp_str.data_mut(), v);
			let text = cx.es.temp_str.view().to_vec();
			let choices = BasePopup::choices(cx, entry);
			EditGroupState::add_edit(cx, choices, Some(limit_label_at.view()), Some(&text), 0x14);
			if BasePopup::exec(cx, entry, 0, None) as u32 != 0 {
				continue;
			}
			let typed = cx.es.entered_text[0].view().to_vec();
			let n = read_decimal(&typed);
			let refused = if n == 0 {
				typed.as_slice() != STR_ZERO.get()
			} else {
				n < 0
			};
			if refused {
				continue;
			}
			let taken = if n < limit.least {
				limit.least
			} else if n > limit.most {
				limit.most
			} else {
				n
			};
			set_value(cx, id, picked, taken);
		}
	});
}

impl PlayerSetupComboBox {
	pub(crate) fn prepare_choices(cx: &mut UiCx<'_>, picker: ComboBoxRef) -> i32 {
		let own = picker_fields(cx, picker);
		let (screen, player) = (
			own.screen.expect("a player setup picker knows its screen"),
			own.player,
		);
		let count = civilization_count(cx);
		// The civilizations taken: the player's and the other players'.
		let civilization = setup(cx, screen).civilization;
		let mut taken = if civilization >= 0 && civilization != count {
			cx.gs.civ_bit(civilization)
		} else {
			0
		};
		for k in 0..players(cx) {
			taken |= cx.gs.civ_bit(civ_of(cx, screen, k));
		}
		// Its list emptied.
		let drop = cx.ui.windows.pickers[picker].picker.list_box.id;
		let base = cx.ui.windows.part_mut::<ListBoxBase>(drop);
		base.rows.clear_names(cx.es);
		base.selected = 0;
		let list = cx.ui.windows.part_mut::<ListBox>(drop);
		list.top = 0;
		list.lines = 0;
		let own = |cx: &UiCx<'_>| civ_of(cx, screen, player);
		let add = |cx: &mut UiCx<'_>, text: Option<Vec<u8>>, id: i32| {
			ComboBox::add_item(cx, picker, text.as_deref(), id);
		};
		// Its own first (none, random or a civilization), then none, random
		// and each civilization that no one has and is playable, but its
		// own.
		{
			let civ = own(cx);
			let text = if civ == 0 {
				label(cx, 0x354)
			} else if civ == civilization_count(cx) {
				label(cx, 0x884)
			} else {
				Some(civ_name(cx, civ))
			};
			add(cx, text, civ);
		}
		let mut rows = 1;
		let mut k = 0;
		while k <= civilization_count(cx) {
			rows += 1;
			if k == 0 && own(cx) != 0 {
				let text = label(cx, 0x354);
				add(cx, text, 0);
			} else if k == civilization_count(cx) && own(cx) != civilization_count(cx) {
				let text = label(cx, 0x884);
				add(cx, text, k);
			} else if !taken & cx.gs.civ_bit(k) != 0 && cx.gs.scenario.game_setup.is_playable(k) {
				let text = civ_name(cx, k);
				add(cx, Some(text), k);
			} else {
				rows -= 1;
			}
			k += 1;
		}
		rows
	}

	/// A picker's slot 0 (0x005852f0): its choices made anew (its own,
	/// none, random and the civilizations no other player has), the open
	/// picker closed, and it opened.
	pub fn open_picker(cx: &mut UiCx<'_>, picker: ComboBoxRef) {
		let (screen, player, x, y, width) = {
			let own = picker_fields(cx, picker);
			(
				own.screen.expect("a player setup picker knows its screen"),
				own.player,
				own.x,
				own.y,
				own.width,
			)
		};
		let rows = Self::prepare_choices(cx, picker);
		// As high as its rows of 19, up to 0x156, below its field.
		let field = cx.ui.windows.pickers[picker].picker.top_bar.id;
		let field_height = |cx: &mut UiCx<'_>| surface_height(cx, SurfaceAt::Form(field)) as i32;
		let lines = 19 * rows;
		let first = field_height(cx);
		let most = field_height(cx) + 0x156;
		let height = if lines + first < most {
			field_height(cx) + lines
		} else {
			field_height(cx) + 0x156
		};
		ComboBox::init(cx, picker, x, y, width, height as u32, Some(screen), 0);
		picker_fonts(cx, picker);
		close_open_picker(cx, screen);
		setup_mut(cx, screen).open_picker = player;
		ComboBox::show_list_box(cx, picker);
		ComboBox::show(cx, picker);
		let civ = civ_of(cx, screen, player);
		ComboBox::set_selected_id(cx, picker, civ);
		sound(cx, SOUND_PICKER);
	}

	/// Its slot 8, a choice (0x005856a0): the player's civilization, a
	/// refresh of the screen.
	pub fn choice_changed(cx: &mut UiCx<'_>, picker: ComboBoxRef) {
		let (screen, player) = {
			let own = picker_fields(cx, picker);
			(
				own.screen.expect("a player setup picker knows its screen"),
				own.player,
			)
		};
		let chosen = cx.ui.windows.pickers[picker].picker.selected_id;
		if chosen != civ_of(cx, screen, player) && chosen != -1 {
			set_civ_of(cx, screen, player, chosen);
			refresh(cx, screen);
		}
		sound(cx, SOUND_CHOICE);
		ComboBox::show(cx, picker);
	}
}
