//! The screens' statics' functions that the rules' crate takes: the TUTR
//! record's part of the tutorial's constructor, its destructor and its
//! deleting destructor.

use civ3_base::symbols::globals;
use civ3_base::{fourcc, vtable};

use crate::engine::dataio::{BlockOwner, DataIOBase};
use crate::object_lifetimes::destruct_dataio;
use crate::state::{Cx, GameState};
use crate::tutorial::{TUTORIAL_BLOCK, Tutorial};

impl Tutorial {
	/// The TUTR record's part of the tutorial's constructor
	/// (Tutorial::Tutorial, whose lessons' popup and screen state are the
	/// interface's, `civ3_ui::screens::screen_statics::tutorial_construct`):
	/// its DataIO, off, with no lessons given and no texts, then "TUTR" and
	/// its block.
	pub fn construct(gs: &mut GameState) {
		let t = &mut gs.tutorial;
		t.io = DataIOBase::new();
		t.io.vtable = vtable!(TUTORIAL_VTABLE);
		t.on = 0;
		t.city_lessons_given = 0;
		t.given = [0; 22];
		t.texts = Default::default();
		t.io.fourcc = fourcc(b"TUTR");
		t.io.set_block_of(BlockOwner::Global(globals::TUTORIAL), &TUTORIAL_BLOCK);
	}

	/// (0x005b08d0) Its texts freed where it is on, then the lessons' popup's
	/// destructor (the interface's, which holds the popup that the original
	/// keeps in the tutorial) and its DataIO's.
	pub fn destruct(cx: &mut Cx<'_>) {
		let tutorial = &mut cx.gs.tutorial;
		if tutorial.on != 0 {
			for text in tutorial.texts.iter_mut() {
				*text = None;
			}
			tutorial.on = 0;
		}
		cx.ui.lesson_popup_end(cx.gs, cx.es);
		destruct_dataio(&mut cx.gs.tutorial.io);
	}
}

/// The TUTR record's slot 0 (Tutorial::delete_this): its destructor, and
/// with `flags` bit 0 the free, which the tutorial, a static object of the
/// game's state, has no counterpart of.
pub fn tutorial_delete(cx: &mut Cx<'_>, flags: u32) {
	Tutorial::destruct(cx);
}

#[cfg(test)]
mod tests {
	use civ3_base::vtable;
	use civ3_engine::state::EngineState;

	use super::*;
	use crate::state::GameState;
	use crate::testing::Headless;

	/// The destructor frees the texts of a tutorial that is on and turns it
	/// off, and leaves the record its base's; one that is off keeps its
	/// texts, as the original frees them only where it is on.
	#[test]
	fn the_destructor_frees_the_texts_of_one_on() {
		for on in [1u8, 0] {
			let mut es = Box::new(EngineState::new());
			let mut gs = GameState::new(&mut es);
			let mut ui = Headless::default();
			gs.tutorial.io.vtable = vtable!(TUTORIAL_VTABLE);
			gs.tutorial.on = on;
			gs.tutorial.given[3] = 2;
			gs.tutorial.texts = std::array::from_fn(|k| Some(vec![k as u8; 4]));
			let mut cx = Cx {
				gs: &mut gs,
				es: &mut es,
				ui: &mut ui,
			};
			tutorial_delete(&mut cx, 1);
			let t = &gs.tutorial;
			assert_eq!(t.on, 0);
			assert_eq!(t.texts.iter().all(Option::is_none), on != 0);
			assert_eq!(t.given[3], 2);
			assert_eq!(t.io.vtable, vtable!(DATAIO_VTABLE));
		}
	}
}
