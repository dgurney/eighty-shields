//! The splash of a new era, fading between the era's illustrations.

use civ3_base::{F32, Fields, FixedString};
use civ3_engine::flc::SpriteRef;
use civ3_engine::regions::WindowId;
use civ3_engine::state::EngineState;

use crate::controls::Button;
use crate::engine::form::Form;
use crate::radio_list::RadioList;
use crate::windows::{ClassId, Embedded, WindowClass, Windows};

/// `civ3::EraSplash` (vtable era_splash_vtable, 0x0066c418; its surface's
/// era_splash_part_vtable, 0x0066c404): the global `era_splash`, as far as
/// its functions read and write it.
#[derive(Fields, Clone, Debug)]
#[save(none)]
pub struct EraSplash {
	#[hash(skip)]
	pub form: Form,
	/// 0x574, the next era's picture, a sprite of the heap, or null
	#[hash(skip)]
	pub next_picture: Option<SpriteRef>,
	/// 0x578, the era's, likewise
	#[hash(skip)]
	pub picture: Option<SpriteRef>,
	/// 0x57c
	pub text: FixedString<0x104>,
	/// 0x680
	pub era: i32,
	/// 0x684, timeGetTime of the last fade step
	pub last_step: u32,
	/// 0x688, timeGetTime as it opened
	pub opened: u32,
	/// 0x68c
	pub faded: i32,
	/// 0x690
	pub alpha: F32,
	/// 0x694
	#[hash(skip)]
	pub choices: Embedded<RadioList>,
	/// 0xd30
	#[hash(skip)]
	pub ok: Embedded<Button>,
	/// 0x1404
	#[hash(skip)]
	pub close_button: Embedded<Button>,
}

impl EraSplash {
	/// How long the era's picture shows before the fade, and the fade's
	/// step, in ms.
	pub const hold_ms: u32 = 2000;
	pub const step_ms: u32 = 80;
}

impl WindowClass for EraSplash {
	const CLASS: ClassId = ClassId::EraSplash;
	fn zeroed(windows: &mut Windows, es: &mut EngineState) -> Self {
		let form = Form::zeroed(windows, es);
		let choices = windows.make::<RadioList>(es);
		let ok = windows.make::<Button>(es);
		let close_button = windows.make::<Button>(es);
		Self {
			form,
			next_picture: None,
			picture: None,
			text: FixedString::new(),
			era: 0,
			last_step: 0,
			opened: 0,
			faded: 0,
			alpha: F32::new(0.0),
			choices,
			ok,
			close_button,
		}
	}
	fn embedded(&self, out: &mut Vec<WindowId>) {
		self.form.embedded(out);
		out.extend([self.choices.id, self.ok.id, self.close_button.id]);
	}
	fn dropped(&self, es: &mut EngineState) {
		self.form.dropped(es);
		for sprite in [self.next_picture, self.picture].into_iter().flatten() {
			es.sprites.remove(sprite);
		}
	}
}

#[cfg(test)]
mod tests {
	use super::*;

	#[test]
	fn layout() {
		for (path, at) in [
			("next_picture", 0x574),
			("picture", 0x578),
			("text", 0x57c),
			("era", 0x680),
			("last_step", 0x684),
			("opened", 0x688),
			("faded", 0x68c),
			("alpha", 0x690),
			("choices", 0x694),
			("ok", 0xd30),
			("close_button", 0x1404),
		] {
			assert_eq!(
				civ3_base::layout::offset_of(
					&<EraSplash as civ3_base::layout::OriginalLayout>::LAYOUT,
					path
				),
				at,
				"{path}"
			);
		}
	}
}
