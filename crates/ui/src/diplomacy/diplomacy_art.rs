//! The diplomacy screen's pictures and names.

use civ3_base::crt::strings::same_ignoring_case;
use civ3_engine::files::{text_open, text_read_line};
use civ3_engine::flc::SpriteRef;
use civ3_engine::pcx::Surface;
use civ3_engine::regions::WindowId;
use civ3_engine::text::text_fields::text_close;
use civ3_engine::text::text_fields::text_read_field_pooled;
use civ3_game::scenario::Scenario;

use crate::diplomacy_form::{DiplomacyForm, TradableItem, TradableLabel};
use crate::source_literals::str_diplomacy_file;
use crate::state::UiCx;

civ3_base::string!(str_agreements = b"AGREEMENTS");
civ3_base::string!(str_alliances = b"ALLIANCES");
civ3_base::string!(str_anger_at_levels = b"ANGER_AT_LEVELS");
civ3_base::string!(str_art_diplomacy_box = b"art\\Advisors\\diplowinbox.pcx");
civ3_base::string!(str_art_diplomacy_consider = b"Art\\Diplomacy\\consider.pcx");
civ3_base::string!(str_art_diplomacy_counter = b"Art\\Diplomacy\\counter.pcx");
civ3_base::string!(str_art_diplomacy_down_arrow = b"Art\\Diplomacy\\downarrow.pcx");
civ3_base::string!(str_art_diplomacy_icons = b"Art\\Diplomacy\\diplo_icons.pcx");
civ3_base::string!(str_art_diplomacy_mp_counter = b"Art\\Diplomacy\\MPcounter.pcx");
civ3_base::string!(str_art_diplomacy_talk_offer = b"Art\\Diplomacy\\talk_offer.pcx");
civ3_base::string!(str_art_diplomacy_up_arrow = b"Art\\Diplomacy\\uparrow.pcx");
civ3_base::string!(str_communications = b"COMMUNICATIONS");
civ3_base::string!(str_embargoes = b"EMBARGOES");
civ3_base::string!(str_gold = b"GOLD");
civ3_base::string!(str_headings = b"HEADINGS");
civ3_base::string!(str_maps = b"MAPS");

fn form_mut<'a>(cx: &'a mut UiCx<'_>, id: WindowId) -> &'a mut DiplomacyForm {
	cx.ui.windows.part_mut::<DiplomacyForm>(id)
}

/// The next line's first field, copied into the text buffer: a name of
/// Text\diplomacy.txt.
fn name(cx: &mut UiCx<'_>) -> TradableLabel {
	text_read_line(cx.es);
	match text_read_field_pooled(cx.es) {
		Some(at) => TradableLabel::Named(at),
		None => TradableLabel::None,
	}
}

impl DiplomacyForm {
	/// The diplomacy screen's art, which its tables' load reads first: each
	/// picture where the scenario resolves it to another path than the one
	/// kept, cut into its sprites; then the names, each section of
	/// Text\diplomacy.txt until one is missing: the AI's moods, the
	/// categories, and the items of those whose items have names of their
	/// own (one name for all of the players' three).
	pub fn load_art(cx: &mut UiCx<'_>, id: WindowId) {
		// The pictures' surface, where the original's frame has it.
		let mut surface = Surface::new(cx);
		let resolve = |cx: &mut UiCx<'_>, name: &[u8]| {
			Scenario::resolve(&mut cx.rules(), name, true).to_vec()
		};
		// A picture read where the scenario resolves it to another path than
		// the one kept.
		let read = |cx: &mut UiCx<'_>, surface: &mut Surface, name: &[u8], kept: usize| {
			let path = resolve(cx, name);
			if same_ignoring_case(&path, form_mut(cx, id).paths[kept].view()) {
				return false;
			}
			form_mut(cx, id).paths[kept].assign(&path);
			surface.read_pcx(cx, &path, None, 0, 0x100, 2);
			true
		};
		let cut = |cx: &mut UiCx<'_>,
		           surface: &Surface,
		           sprite: SpriteRef,
		           x: i32,
		           y: i32,
		           w: i32,
		           h: i32| {
			let mut lent = std::mem::take(&mut cx.es.sprites[sprite]);
			lent.from_surface(cx.es, Some(surface), x, y, w, h, 1, 1);
			cx.es.sprites[sprite] = lent;
		};
		let size = |cx: &UiCx<'_>, surface: &Surface| match surface.jgl_surface {
			Some(graphics) => {
				let jgl = &cx.es.jgl_state.surfaces[graphics];
				(jgl.get_width(), jgl.get_height())
			}
			None => (0, 0),
		};
		// A sprite of the whole picture, its height asked first.
		let whole = |cx: &mut UiCx<'_>,
		             surface: &mut Surface,
		             name: &[u8],
		             kept: usize,
		             sprite: SpriteRef| {
			if !read(cx, surface, name, kept) {
				return;
			}
			let (w, h) = size(cx, surface);
			cut(cx, surface, sprite, 0, 0, w as i32, h as i32);
			surface.release_surface(cx.es);
		};
		let arrow = |cx: &mut UiCx<'_>,
		             surface: &mut Surface,
		             name: &[u8],
		             kept: usize,
		             sprite: SpriteRef| {
			if !read(cx, surface, name, kept) {
				return;
			}
			cut(cx, surface, sprite, 0, 0, 0x1a, 0x18);
			surface.release_surface(cx.es);
		};
		let f = form_mut(cx, id);
		let (talk, proposal, trade, up, down, person, box_) = (
			f.talk_art.0,
			f.proposal_art.0,
			f.trade_art.0,
			f.up_arrow.0,
			f.down_arrow.0,
			f.person_art.0,
			f.advice_box.0,
		);
		let (expanded, icons) = (f.expanded_icons.map(|s| s.0), f.icons.map(|s| s.0));
		whole(
			cx,
			&mut surface,
			str_art_diplomacy_talk_offer.get(),
			DiplomacyForm::talk_art_path,
			talk,
		);
		whole(
			cx,
			&mut surface,
			str_art_diplomacy_consider.get(),
			DiplomacyForm::proposal_art_path,
			proposal,
		);
		whole(
			cx,
			&mut surface,
			str_art_diplomacy_counter.get(),
			DiplomacyForm::trade_art_path,
			trade,
		);
		arrow(
			cx,
			&mut surface,
			str_art_diplomacy_up_arrow.get(),
			DiplomacyForm::up_arrow_path,
			up,
		);
		arrow(
			cx,
			&mut surface,
			str_art_diplomacy_down_arrow.get(),
			DiplomacyForm::down_arrow_path,
			down,
		);
		whole(
			cx,
			&mut surface,
			str_art_diplomacy_mp_counter.get(),
			DiplomacyForm::person_art_path,
			person,
		);
		if read(
			cx,
			&mut surface,
			str_art_diplomacy_icons.get(),
			DiplomacyForm::icons_path,
		) {
			// Each category's two icons: the large in the picture's first
			// column, the small in a column of their own.
			for k in 0..11 {
				cut(cx, &surface, expanded[k], 0, 0x27 * k as i32, 0x25, 0x25);
				cut(cx, &surface, icons[k], 0xe6, 0x13 * k as i32, 0x12, 0x12);
			}
			surface.release_surface(cx.es);
		}
		whole(
			cx,
			&mut surface,
			str_art_diplomacy_box.get(),
			DiplomacyForm::advice_box_path,
			box_,
		);
		// The names, each section of Text\diplomacy.txt until one is missing.
		let words = resolve(cx, str_diplomacy_file.get());
		form_mut(cx, id).paths[DiplomacyForm::words_path].assign(&words);
		DiplomacyForm::load_names(cx, id, &words);
		surface.destruct(cx);
	}

	/// The AI's moods, the categories, and the items of those whose items
	/// have names of their own, from `words`' sections: a list made anew of
	/// `count` items, each with its line's name, or all with one line's.
	fn load_names(cx: &mut UiCx<'_>, id: WindowId, words: &[u8]) {
		let open =
			|cx: &mut UiCx<'_>, section: &[u8]| !text_open(cx.es, Some(words), Some(section));
		let list = |cx: &mut UiCx<'_>, count: usize, one: bool| -> Vec<TradableItem> {
			let mut items = vec![TradableItem::default(); count];
			if one {
				let shared = name(cx);
				for item in &mut items {
					item.label = shared;
				}
			} else {
				for item in &mut items {
					item.label = name(cx);
				}
			}
			items
		};
		if !open(cx, str_anger_at_levels.get()) {
			return;
		}
		for k in 0..5 {
			let mood = match name(cx) {
				TradableLabel::Named(at) => Some(at),
				_ => None,
			};
			form_mut(cx, id).moods[k] = mood;
		}
		if !open(cx, str_headings.get()) {
			return;
		}
		form_mut(cx, id).categories = None;
		let categories = list(cx, 11, false);
		form_mut(cx, id).categories = Some(categories);
		for (section, k, count, one) in [
			(str_agreements, 0, 3, false),
			(str_alliances, 1, 32, true),
			(str_embargoes, 2, 32, true),
			(str_maps, 3, 2, false),
			(str_communications, 4, 32, true),
			(str_gold, 7, 2, false),
		] {
			if !open(cx, section.get()) {
				return;
			}
			form_mut(cx, id).items[k] = None;
			let items = list(cx, count, one);
			form_mut(cx, id).items[k] = Some(items);
		}
		text_close(cx.es);
	}
}
