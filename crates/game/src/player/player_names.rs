//! The players' names, titles and colours, and their civilizations'
//! players. A player with a custom leader (the new game's screen, a network
//! game's setup) has its own texts where they are set, else its RACE
//! record's, whose getters also set the grammar's gender and plurality for
//! the text that follows.

use civ3_base::FixedString;
use civ3_engine::flc::drawing_palette;
use civ3_engine::state::EngineState;
use civ3_engine::text::text_helpers::text_change_case;
use civ3_jgl::palette::JglPalette;

use crate::biq::civilization::GameRace;
use crate::player::{CustomText, Leader};
use crate::state::{Cx, GameState, scenario};

fn race_of(gs: &GameState, player: i32) -> &GameRace {
	scenario::civilization(gs, gs.players[player as usize].race)
}

/// The grammar's gender for the text that follows, in the singular.
fn set_gender(es: &mut EngineState, gender: i32) {
	es.text_param_default_plural = 0;
	es.text_param_default_gender = gender;
}

/// Whether a text is set: its first byte, as the original tests it.
fn set<const N: usize>(t: &FixedString<N>) -> bool {
	t.data()[0] != 0
}

/// A colour scheme's palette entry, as an opaque RGB555 pixel: the original
/// asks `JGLSys::screen_mask` (slot 0xb4), which answers 0 (jgl's BufferFormat).
/// A scheme's palette always has its jgl palette once the unit art's
/// palettes load; a scheme without one, or past the 32 (a player's colour
/// from an edited save), is black here, where the original reads the bytes
/// at address 0 or past the palettes.
fn scheme_pixel(es: &mut EngineState, scheme: i32, entry: u32) -> u32 {
	let palette = usize::try_from(scheme)
		.ok()
		.and_then(|scheme| es.unit_art.palettes.get(scheme))
		.copied()
		.flatten()
		.and_then(|p| es.palettes.get(p))
		.and_then(drawing_palette);
	let rgb = match palette {
		Some(palette) => JglPalette::entry_colour(&mut es.jgl_state, palette, entry),
		None => [0; 3],
	};
	let (r, g, b) = (u32::from(rgb[0]), u32::from(rgb[1]), u32::from(rgb[2]));
	(((r >> 3 | 0xffe0_0000) << 5 | g >> 3) << 5) | b >> 3
}

/// A label's text by its index, as the text buffer's check_ptr gives it,
/// empty where it gives none.
fn label(gs: &GameState, es: &EngineState, index: u32) -> Vec<u8> {
	crate::state::labels::get(gs, es, index * crate::labels::ORIGINAL_POINTER_SIZE)
		.unwrap_or_default()
		.to_vec()
}

/// A pronoun's label into `out`, at most `size` bytes with its NUL, with the
/// default parameter's text replaced.
fn pronoun(gs: &GameState, es: &EngineState, key: u32, out: &mut [u8], size: i32) {
	let text = label(gs, es, key);
	let n = usize::try_from(size).map_or(out.len(), |size| size.min(out.len()));
	civ3_io::cp1252::copy_bounded(&mut out[..n], &text);
	text_change_case(out, 0);
}

pub(crate) fn custom_text(leader: &Leader, field: CustomText) -> Vec<u8> {
	match field {
		CustomText::LeaderName => leader.custom_leader_name.view().to_vec(),
		CustomText::LeaderTitle => leader.custom_leader_title.view().to_vec(),
		CustomText::FormalName => leader.custom_formal_name.view().to_vec(),
		CustomText::Noun => leader.custom_noun.view().to_vec(),
		CustomText::Adjective => leader.custom_adjective.view().to_vec(),
	}
}

impl Leader {
	/// Its civilization's adjective, its own where it is set.
	pub fn civ_adjective(gs: &GameState, player: i32) -> Vec<u8> {
		let leader = &gs.players[player as usize];
		if set(&leader.custom_adjective) {
			return custom_text(leader, CustomText::Adjective);
		}
		race_of(gs, player).adjective().to_vec()
	}

	/// Its civilization's noun, its own where it is set.
	pub fn civ_noun(cx: &mut Cx<'_>, player: i32) -> Vec<u8> {
		let leader = &cx.gs.players[player as usize];
		if set(&leader.custom_noun) {
			return custom_text(leader, CustomText::Noun);
		}
		race_of(cx.gs, player).noun(cx.es).to_vec()
	}

	pub fn copy_custom_text(&mut self, field: CustomText, text: &[u8]) {
		match field {
			CustomText::LeaderName => self.custom_leader_name.assign_truncated(text),
			CustomText::LeaderTitle => self.custom_leader_title.assign_truncated(text),
			CustomText::FormalName => self.custom_formal_name.assign_truncated(text),
			CustomText::Noun => self.custom_noun.assign_truncated(text),
			CustomText::Adjective => self.custom_adjective.assign_truncated(text),
		}
	}

	/// Its civilization's formal name, its own where it is set.
	pub fn civ_formal_name(cx: &mut Cx<'_>, player: i32) -> Vec<u8> {
		let leader = &cx.gs.players[player as usize];
		if set(&leader.custom_formal_name) {
			return custom_text(leader, CustomText::FormalName);
		}
		race_of(cx.gs, player).name(cx.es).to_vec()
	}

	/// Its leader's name (leader_name_text's).
	pub fn leader_name(cx: &mut Cx<'_>, player: i32) -> Vec<u8> {
		Leader::leader_name_text(cx, player)
	}

	/// Its leader's title (leader_title_text's).
	pub fn leader_title(cx: &mut Cx<'_>, player: i32) -> Vec<u8> {
		Leader::leader_title_text(cx, player)
	}

	/// Its leader's name: its own, with its gender, where it is set, else
	/// its civilization's.
	pub fn leader_name_text(cx: &mut Cx<'_>, player: i32) -> Vec<u8> {
		let leader = &cx.gs.players[player as usize];
		if !set(&leader.custom_leader_name) {
			return race_of(cx.gs, player).leader_name_text(cx.es).to_vec();
		}
		let (gender, name) = (
			leader.custom_gender,
			custom_text(leader, CustomText::LeaderName),
		);
		set_gender(cx.es, gender);
		name
	}

	/// Its leader's title. A custom title takes the gender of the custom
	/// leader, or of the civilization's where only the title is set.
	pub fn leader_title_text(cx: &mut Cx<'_>, player: i32) -> Vec<u8> {
		let leader = &cx.gs.players[player as usize];
		if !set(&leader.custom_leader_title) {
			return race_of(cx.gs, player).leader_title_text(cx.es).to_vec();
		}
		let gender = if set(&leader.custom_leader_name) {
			leader.custom_gender
		} else {
			race_of(cx.gs, player).leader_gender
		};
		let title = custom_text(leader, CustomText::LeaderTitle);
		set_gender(cx.es, gender);
		title
	}

	/// Its leader's gender: its own where its leader's name is set.
	pub fn leader_gender(gs: &GameState, player: i32) -> i32 {
		let leader = &gs.players[player as usize];
		if set(&leader.custom_leader_name) {
			return leader.custom_gender;
		}
		race_of(gs, player).leader_gender
	}

	/// "he" or "she" (the labels 0xe9 and 0xea), at most `size` bytes with
	/// its NUL, into `out`, with the default parameter's text replaced.
	pub fn leader_pronoun(cx: &mut Cx<'_>, player: i32, out: &mut [u8], size: i32) {
		let key = if Leader::leader_gender(cx.gs, player) == 1 {
			0xea
		} else {
			0xe9
		};
		pronoun(cx.gs, cx.es, key, out, size);
	}

	/// Its possessive, "his" or "her" (the labels 0xe7 and 0xe8), as
	/// leader_pronoun (0x0055a130).
	pub fn leader_possessive(cx: &mut Cx<'_>, player: i32, out: &mut [u8], size: i32) {
		let key = if Leader::leader_gender(cx.gs, player) == 1 {
			0xe8
		} else {
			0xe7
		};
		pronoun(cx.gs, cx.es, key, out, size);
	}

	/// GameRace::getColor, getTextColor, getTextDarkColor, and
	/// getTextContrastColor read four consecutive entries in the unit palette.
	pub fn color(cx: &mut Cx<'_>, player: i32) -> u32 {
		scheme_pixel(cx.es, cx.gs.players[player as usize].colour, 0x42)
	}

	pub fn text_color(cx: &mut Cx<'_>, player: i32) -> u32 {
		scheme_pixel(cx.es, cx.gs.players[player as usize].colour, 0x43)
	}

	pub fn text_dark_color(cx: &mut Cx<'_>, player: i32) -> u32 {
		scheme_pixel(cx.es, cx.gs.players[player as usize].colour, 0x44)
	}

	pub fn text_contrast_color(cx: &mut Cx<'_>, player: i32) -> u32 {
		let text = scheme_pixel(cx.es, cx.gs.players[player as usize].colour, 0x45);
		// Palette 23 uses the transparency key for contrast. Its adjacent
		// shade keeps the label visible without changing the unit art.
		if text == cx.es.color_key {
			Leader::text_dark_color(cx, player)
		} else {
			text
		}
	}
}

impl GameRace {
	/// A colour scheme's colour, as a pixel of the screen's format. The
	/// record's `this` is unread: the colours are the scheme's.
	pub fn color(&self, es: &mut EngineState, scheme: i32) -> u32 {
		scheme_pixel(es, scheme, 0x42)
	}

	/// The player that plays the civilization, of those up to the game's
	/// last, or -1; the original runs over all 32 and compares those alone.
	pub fn player(&self, gs: &GameState) -> i32 {
		let last = gs.game.last_player;
		(0..Leader::COUNT as i32)
			.find(|&i| i <= last && gs.players[i as usize].race == self.id)
			.unwrap_or(-1)
	}

	/// Its bit of the game's races in play, not 0 where one does.
	pub fn is_active_race(&self, gs: &GameState) -> u32 {
		gs.civ_in_play(self.id)
	}
}

/// A ruler's title of government `gov` for a leader of `gender` (0 or 1),
/// one of its pairs drawn at random by the C runtime's rand where it has
/// more than none, the masculine one where the pair has no feminine
/// (thiscall on an object it does not read).
///
/// The titles are four pairs of two, which the original indexes by pair and
/// gender unchecked: a gender other than 0 or 1 (an edited save's custom
/// leader's) reads the title it reaches among the eight, and a pair or
/// gender past them (a scenario of more than four pairs) has no title,
/// where the original reads on past them.
pub fn leader_title<'a>(cx: &'a mut Cx<'_>, gov: i32, gender: i32) -> &'a [u8] {
	let pairs = scenario::government(cx.gs, gov).ruler_title_pairs & 0xffff;
	let pair = if pairs == 0 {
		0
	} else {
		(cx.es.rand.rand() as i32 % pairs) & 0xffff
	};
	let g = scenario::government(cx.gs, gov);
	let title = |k: i32| -> &'a [u8] {
		if (0..8).contains(&k) {
			g.ruler_titles[(k / 2) as usize][(k % 2) as usize].view()
		} else {
			&[]
		}
	};
	let chosen = title(pair * 2 + gender);
	if chosen.is_empty() {
		title(pair * 2)
	} else {
		chosen
	}
}
