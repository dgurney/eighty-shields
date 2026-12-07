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
use crate::source_literals::STR_DIPLOMACY_FILE;
use crate::state::UiCx;

civ3_base::string!(STR_AGREEMENTS = b"AGREEMENTS");
civ3_base::string!(STR_ALLIANCES = b"ALLIANCES");
const STR_ANGER_AT_LEVELS: &[u8] = b"ANGER_AT_LEVELS";
const STR_ART_DIPLOMACY_BOX: &[u8] = b"art\\Advisors\\diplowinbox.pcx";
const STR_ART_DIPLOMACY_CONSIDER: &[u8] = b"Art\\Diplomacy\\consider.pcx";
const STR_ART_DIPLOMACY_COUNTER: &[u8] = b"Art\\Diplomacy\\counter.pcx";
const STR_ART_DIPLOMACY_DOWN_ARROW: &[u8] = b"Art\\Diplomacy\\downarrow.pcx";
const STR_ART_DIPLOMACY_ICONS: &[u8] = b"Art\\Diplomacy\\diplo_icons.pcx";
const STR_ART_DIPLOMACY_MP_COUNTER: &[u8] = b"Art\\Diplomacy\\MPcounter.pcx";
const STR_ART_DIPLOMACY_TALK_OFFER: &[u8] = b"Art\\Diplomacy\\talk_offer.pcx";
const STR_ART_DIPLOMACY_UP_ARROW: &[u8] = b"Art\\Diplomacy\\uparrow.pcx";
civ3_base::string!(STR_COMMUNICATIONS = b"COMMUNICATIONS");
civ3_base::string!(STR_EMBARGOES = b"EMBARGOES");
civ3_base::string!(STR_GOLD = b"GOLD");
const STR_HEADINGS: &[u8] = b"HEADINGS";
civ3_base::string!(STR_MAPS = b"MAPS");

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
			STR_ART_DIPLOMACY_TALK_OFFER,
			DiplomacyForm::TALK_ART_PATH,
			talk,
		);
		whole(
			cx,
			&mut surface,
			STR_ART_DIPLOMACY_CONSIDER,
			DiplomacyForm::PROPOSAL_ART_PATH,
			proposal,
		);
		whole(
			cx,
			&mut surface,
			STR_ART_DIPLOMACY_COUNTER,
			DiplomacyForm::TRADE_ART_PATH,
			trade,
		);
		arrow(
			cx,
			&mut surface,
			STR_ART_DIPLOMACY_UP_ARROW,
			DiplomacyForm::UP_ARROW_PATH,
			up,
		);
		arrow(
			cx,
			&mut surface,
			STR_ART_DIPLOMACY_DOWN_ARROW,
			DiplomacyForm::DOWN_ARROW_PATH,
			down,
		);
		whole(
			cx,
			&mut surface,
			STR_ART_DIPLOMACY_MP_COUNTER,
			DiplomacyForm::PERSON_ART_PATH,
			person,
		);
		if read(
			cx,
			&mut surface,
			STR_ART_DIPLOMACY_ICONS,
			DiplomacyForm::ICONS_PATH,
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
			STR_ART_DIPLOMACY_BOX,
			DiplomacyForm::ADVICE_BOX_PATH,
			box_,
		);
		// The names, each section of Text\diplomacy.txt until one is missing.
		let words = resolve(cx, STR_DIPLOMACY_FILE);
		form_mut(cx, id).paths[DiplomacyForm::WORDS_PATH].assign(&words);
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
		if !open(cx, STR_ANGER_AT_LEVELS) {
			return;
		}
		for k in 0..5 {
			let mood = match name(cx) {
				TradableLabel::Named(at) => Some(at),
				_ => None,
			};
			form_mut(cx, id).moods[k] = mood;
		}
		if !open(cx, STR_HEADINGS) {
			return;
		}
		form_mut(cx, id).categories = None;
		let categories = list(cx, 11, false);
		form_mut(cx, id).categories = Some(categories);
		for (section, k, count, one) in [
			(STR_AGREEMENTS, 0, 3, false),
			(STR_ALLIANCES, 1, 32, true),
			(STR_EMBARGOES, 2, 32, true),
			(STR_MAPS, 3, 2, false),
			(STR_COMMUNICATIONS, 4, 32, true),
			(STR_GOLD, 7, 2, false),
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
