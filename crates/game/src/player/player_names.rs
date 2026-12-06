//! The players' names, titles and colours, and their civilizations'
//! players. A player with a custom leader (the new game's screen, a network
//! game's setup) has its own texts where they are set, else its RACE
//! record's, whose getters also set the grammar's gender and plurality for
//! the text that follows.

use civ3_base::FixedString;
use civ3_base::raw::Raw;
use civ3_base::text::TextRead;
use civ3_engine::flc::drawing_palette;
use civ3_engine::state::EngineState;
use civ3_engine::text::text_helpers::text_change_case;
use civ3_jgl::palette::Palette as JglPalette;

use crate::biq::civilization::Civilization;
use crate::player::{CustomText, Player};
use crate::state::{Cx, GameState, scenario};

fn race_of(gs: &GameState, player: i32) -> &Civilization {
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
/// asks jgl's IsRGB565 (slot 0xb4), which answers 0 (jgl's SurfaceFormat).
/// A scheme's palette always has its jgl palette once the unit art's
/// palettes load; a scheme without one, or past the 32 (a player's colour
/// from an edited save), is black here, where the original reads the bytes
/// at address 0 or past the palettes.
fn scheme_pixel(es: &mut EngineState, scheme: i32, entry: u32) -> u32 {
	let palette = es
		.unit_art
		.palettes
		.get(scheme as u32 as usize)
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

/// The bytes of a text and its NUL run over a custom leader's fields in
/// turn, as strcpy writes them: each field takes its size of them, or what
/// is left.
struct Spill<'a> {
	text: &'a [u8],
	at: usize,
}

impl Spill<'_> {
	fn total(&self) -> usize {
		self.text.len() + 1
	}

	/// The next bytes into a field of `size` bytes, or past it where `to`
	/// is none (padding nothing reads).
	fn field(&mut self, to: Option<&mut [u8]>, size: usize) {
		if self.at >= self.total() {
			return;
		}
		let n = size.min(self.total() - self.at);
		if let Some(to) = to {
			if self.at < self.text.len() {
				let k = n.min(self.text.len() - self.at);
				to[..k].copy_from_slice(&self.text[self.at..self.at + k]);
			}
			if self.at + n == self.total() {
				to[n - 1] = 0;
			}
		}
		self.at += n;
	}

	/// The next bytes into a number's bytes.
	fn value<T: Raw>(&mut self, v: &mut T) {
		let mut bytes = [0u8; 8];
		v.store_le(&mut bytes[..T::SIZE]);
		self.field(Some(&mut bytes[..T::SIZE]), T::SIZE);
		*v = T::load_le(&bytes[..T::SIZE]);
	}
}

/// A label's text by its index, as the text buffer's check_ptr gives it,
/// empty where it gives none.
fn label(gs: &GameState, es: &EngineState, index: u32) -> Vec<u8> {
	crate::state::labels::get(gs, es, index * crate::labels::original_pointer_size)
		.unwrap_or_default()
		.to_vec()
}

/// A pronoun's label into `out`, at most `size` bytes with its NUL, with the
/// default parameter's text replaced.
fn pronoun(cx: &mut Cx<'_>, key: u32, out: &mut [u8], size: i32) {
	let text = label(cx.gs, cx.es, key);
	let n = (size as u32 as usize).min(out.len());
	civ3_io::cp1252::copy_bounded(&mut out[..n], &text);
	text_change_case(out, 0);
}

/// A custom leader's text as the original reads it, a C string from its
/// field: one that copy_custom_text ran past its field, without a NUL in it,
/// reads on through the fields after it as far as pad1 (0x11b6), which
/// nothing writes.
pub(crate) fn custom_text(p: &Player, field: CustomText) -> Vec<u8> {
	let mut r = TextRead::new();
	let first = field as usize;
	if first == 0 {
		r.from_text(&p.custom_leader_name);
	}
	if first <= 1 {
		r.from_text(&p.custom_leader_title);
	}
	if first <= 2 {
		r.from_text(&p.custom_formal_name);
	}
	if first <= 3 {
		r.from_text(&p.custom_noun);
	}
	r.from_text(&p.custom_adjective)
		.from_value(p.custom_gender)
		.from_value(p.custom_198)
		.from_value(p.arrays_allocated)
		.from_value(p.destroyed_by);
	r.take()
}

impl Player {
	/// Its civilization's adjective, its own where it is set.
	pub fn civ_adjective(gs: &mut GameState, player: i32) -> Vec<u8> {
		let p = &gs.players[player as usize];
		if set(&p.custom_adjective) {
			return custom_text(p, CustomText::adjective);
		}
		race_of(gs, player).get_adjective().to_vec()
	}

	/// Its civilization's noun, its own where it is set.
	pub fn civ_noun(cx: &mut Cx<'_>, player: i32) -> Vec<u8> {
		let p = &cx.gs.players[player as usize];
		if set(&p.custom_noun) {
			return custom_text(p, CustomText::noun);
		}
		race_of(cx.gs, player).get_noun(cx.es).to_vec()
	}

	/// The hotseat setup copies its records' texts (0x104 bytes each) with
	/// strcpy into the custom leader's fields of 0x18 to 0x28 bytes. A
	/// longer text runs on, its NUL included, into the fields after it in
	/// the player, as far as hotseat_accepted: 0x104 bytes from
	/// custom_leader_name end at 0x1200, before password. Those fields are
	/// saved, so the spill is written into each in turn. Only a crafted
	/// network record, which the setup takes whole from another machine,
	/// runs a text past hotseat_accepted: the original's goes on into the
	/// password and after, and the rewrite's stops there.
	pub fn copy_custom_text(&mut self, field: CustomText, text: &[u8]) {
		let p = self;
		let mut s = Spill {
			text: civ3_base::text::until_nul(text),
			at: 0,
		};
		let first = field as usize;
		// The fields from custom_leader_name to hotseat_accepted, in the
		// player's order; pad1 (0x11b6, 2 bytes) after destroyed_by, which
		// nothing reads, is passed over.
		for k in first..16 {
			match k {
				0 => s.field(Some(p.custom_leader_name.data_mut()), 0x20),
				1 => s.field(Some(p.custom_leader_title.data_mut()), 0x18),
				2 => s.field(Some(p.custom_formal_name.data_mut()), 0x28),
				3 => s.field(Some(p.custom_noun.data_mut()), 0x28),
				4 => s.field(Some(p.custom_adjective.data_mut()), 0x28),
				5 => s.value(&mut p.custom_gender),
				6 => s.value(&mut p.custom_198),
				7 => s.value(&mut p.arrays_allocated),
				8 => s.value(&mut p.destroyed_by),
				9 => s.field(None, 2),
				10 => {
					for part in &mut p.score_parts {
						let mut bits = part.stored();
						s.value(&mut bits);
						*part = civ3_base::F32::from_stored(bits);
					}
				}
				11 => s.value(&mut p.airbase_count),
				12 => {
					for v in &mut p.victory_points {
						s.value(v);
					}
				}
				13 => s.value(&mut p.radar_tower_count),
				14 => s.value(&mut p.outpost_count),
				_ => s.field(Some(&mut p.hotseat_accepted), 32),
			}
		}
	}

	/// Its civilization's formal name, its own where it is set.
	pub fn civ_formal_name(cx: &mut Cx<'_>, player: i32) -> Vec<u8> {
		let p = &cx.gs.players[player as usize];
		if set(&p.custom_formal_name) {
			return custom_text(p, CustomText::formal_name);
		}
		race_of(cx.gs, player).get_name(cx.es).to_vec()
	}

	/// Its leader's name (leader_name_text's).
	pub fn leader_name(cx: &mut Cx<'_>, player: i32) -> Vec<u8> {
		Player::leader_name_text(cx, player)
	}

	/// Its leader's title (leader_title_text's).
	pub fn leader_title(cx: &mut Cx<'_>, player: i32) -> Vec<u8> {
		Player::leader_title_text(cx, player)
	}

	/// Its leader's name: its own, with its gender, where it is set, else
	/// its civilization's.
	pub fn leader_name_text(cx: &mut Cx<'_>, player: i32) -> Vec<u8> {
		let p = &cx.gs.players[player as usize];
		if !set(&p.custom_leader_name) {
			return race_of(cx.gs, player).get_leader_name_text(cx.es).to_vec();
		}
		let (gender, name) = (p.custom_gender, custom_text(p, CustomText::leader_name));
		set_gender(cx.es, gender);
		name
	}

	/// Its leader's title. A custom title takes the gender of the custom
	/// leader, or of the civilization's where only the title is set.
	pub fn leader_title_text(cx: &mut Cx<'_>, player: i32) -> Vec<u8> {
		let p = &cx.gs.players[player as usize];
		if !set(&p.custom_leader_title) {
			return race_of(cx.gs, player).get_leader_title_text(cx.es).to_vec();
		}
		let gender = if set(&p.custom_leader_name) {
			p.custom_gender
		} else {
			race_of(cx.gs, player).leader_gender
		};
		let title = custom_text(p, CustomText::leader_title);
		set_gender(cx.es, gender);
		title
	}

	/// Its leader's gender: its own where its leader's name is set.
	pub fn leader_gender(gs: &mut GameState, player: i32) -> i32 {
		let p = &gs.players[player as usize];
		if set(&p.custom_leader_name) {
			return p.custom_gender;
		}
		race_of(gs, player).leader_gender
	}

	/// "he" or "she" (the labels 0xe9 and 0xea), at most `size` bytes with
	/// its NUL, into `out`, with the default parameter's text replaced.
	pub fn leader_pronoun(cx: &mut Cx<'_>, player: i32, out: &mut [u8], size: i32) {
		let key = if Player::leader_gender(cx.gs, player) == 1 {
			0xea
		} else {
			0xe9
		};
		pronoun(cx, key, out, size);
	}

	/// Its possessive, "his" or "her" (the labels 0xe7 and 0xe8), as
	/// leader_pronoun (0x0055a130).
	pub fn leader_possessive(cx: &mut Cx<'_>, player: i32, out: &mut [u8], size: i32) {
		let key = if Player::leader_gender(cx.gs, player) == 1 {
			0xe8
		} else {
			0xe7
		};
		pronoun(cx, key, out, size);
	}

	/// Its colours: the civilization's (the scheme's entry 0x42), the dark
	/// one (0x43), the bright one (0x44) and the text's (0x45).
	pub fn civ_color(cx: &mut Cx<'_>, player: i32) -> u32 {
		let colour = cx.gs.players[player as usize].colour;
		race_of(cx.gs, player).civ_color(cx.gs, cx.es, colour)
	}

	pub fn dark_color(cx: &mut Cx<'_>, player: i32) -> u32 {
		let colour = cx.gs.players[player as usize].colour;
		race_of(cx.gs, player).dark_color(cx.gs, cx.es, colour)
	}

	pub fn color(cx: &mut Cx<'_>, player: i32) -> u32 {
		let colour = cx.gs.players[player as usize].colour;
		race_of(cx.gs, player).color(cx.gs, cx.es, colour)
	}

	pub fn text_color(cx: &mut Cx<'_>, player: i32) -> u32 {
		let colour = cx.gs.players[player as usize].colour;
		race_of(cx.gs, player).text_color(cx.gs, cx.es, colour)
	}
}

impl Civilization {
	/// A colour scheme's colour, as a pixel of the screen's format. The
	/// record's `this` is unread: the colours are the scheme's.
	pub fn civ_color(&self, gs: &GameState, es: &mut EngineState, scheme: i32) -> u32 {
		scheme_pixel(es, scheme, 0x42)
	}

	/// Its dark colour [guess: by its place between the civilization's 0x42
	/// and the bright 0x44].
	pub fn dark_color(&self, gs: &GameState, es: &mut EngineState, scheme: i32) -> u32 {
		scheme_pixel(es, scheme, 0x43)
	}

	/// Its bright colour.
	pub fn color(&self, gs: &GameState, es: &mut EngineState, scheme: i32) -> u32 {
		scheme_pixel(es, scheme, 0x44)
	}

	pub fn text_color(&self, gs: &GameState, es: &mut EngineState, scheme: i32) -> u32 {
		scheme_pixel(es, scheme, 0x45)
	}

	/// The player that plays the civilization, of those up to the game's
	/// last, or -1; the original runs over all 32 and compares those alone.
	pub fn player(&self, gs: &GameState) -> i32 {
		let last = gs.game.last_player;
		for i in 0..Player::count as i32 {
			if i <= last && gs.players[i as usize].race == self.id {
				return i;
			}
		}
		-1
	}

	/// Its bit of the game's races in play, not 0 where one does.
	pub fn in_play(&self, gs: &GameState) -> u32 {
		(1u32 << (self.id as u32 & 31)) & gs.game.races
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
	let pairs = (scenario::government(cx.gs, gov).ruler_title_pairs as u32) & 0xffff;
	let pair = if pairs == 0 {
		0
	} else {
		((cx.es.rand.rand() as i32 % pairs as i32) as u32) & 0xffff
	};
	let g = scenario::government(cx.gs, gov);
	let title = |k: i32| -> &'a [u8] {
		if (0..8).contains(&k) {
			g.ruler_titles[(k / 2) as usize][(k % 2) as usize].view()
		} else {
			&[]
		}
	};
	let chosen = title((pair as i32).wrapping_mul(2).wrapping_add(gender));
	if !chosen.is_empty() {
		return chosen;
	}
	title((pair as i32).wrapping_mul(2))
}
