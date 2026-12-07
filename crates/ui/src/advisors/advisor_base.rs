//! The advisors' base class (`crate::advisor_base`): its word box, which
//! fades, its constructor and destructor, and the slots that many classes
//! share.

use civ3_base::Vtable;
use civ3_core::timer;
use civ3_engine::feedback::{feedback_on, feedback_play};
use civ3_engine::pcx::{Surface, SurfaceClass};
use civ3_engine::regions::WindowId;
use civ3_game::audio_policy::play_sound_effect;

use crate::advisor_base::Advisor;
use crate::advisors::AdvisorWords;
use crate::advisors_form::AdvisorsForm;
use crate::controls::button_input::draw_sprite;
use crate::controls::ui_styles::font_get;
use crate::controls::window::window_refresh;
use crate::dispatch;
use crate::engine::form::{Form, SurfaceAt};
use crate::engine::text::text_alignment::SurfaceTextAlignment;
use crate::engine::text::text_flow::SurfaceTextFlow;
use crate::engine::text::text_markup::SurfaceTextMarkup;
use crate::main_screen::MainScreen;
use crate::state::UiCx;

pub(crate) mod source_literals {
	civ3_base::string!(pub str_mouseoverleft = b"mouseoverleft");
}

/// "More"
const label_more: u32 = 0x4a0;

fn now() -> u32 {
	timer::milliseconds()
}

fn on_word_box(x: i32, y: i32) -> bool {
	(0x32c..=0x3ea).contains(&x) && (0x75..=0xef).contains(&y)
}

fn say_next(cx: &mut UiCx<'_>, id: WindowId) {
	let advisor = dispatch::kind(cx, id);
	AdvisorWords::advice(cx, advisor);
}

/// The screen's player (the main screen's).
pub(crate) fn screen_player(cx: &UiCx<'_>) -> i32 {
	cx.ui
		.windows
		.part::<MainScreen>(cx.ui.main_screen.id)
		.screen_player
}

/// A window's class's vtables: its own and its form's surface's, which its
/// constructors and destructors write.
pub(crate) fn set_class(cx: &mut UiCx<'_>, id: WindowId, vtable: Vtable, part: Vtable) {
	cx.ui.windows.window_mut(id).vtable = vtable;
	cx.ui.windows.part_mut::<Form>(id).surface.surface_vtable = SurfaceClass {
		vtable: part,
		owner_window: Some(id),
	};
}

/// An interface sound effect.
pub(crate) fn sound(cx: &mut UiCx<'_>, effect: u32) {
	play_sound_effect(&mut cx.rules(), effect);
}

/// The advisors' form.
pub(crate) fn advisors(cx: &UiCx<'_>) -> WindowId {
	cx.ui.advisors.id
}

impl AdvisorWords {
	/// An advisor's word, none for advisor 6.
	pub fn word(&self, advisor: i32) -> Option<&civ3_base::FixedString<0x100>> {
		if advisor == 6 {
			None
		} else {
			Some(&self.words[advisor as usize])
		}
	}
}

impl Advisor {
	/// Its constructor: its form's, its sprite's, then its vtables.
	pub fn construct(cx: &mut UiCx<'_>, id: WindowId) {
		Form::construct(cx, id);
		cx.ui.windows.part_mut::<Advisor>(id).sprite = civ3_engine::flc::Sprite::new();
		set_class(
			cx,
			id,
			civ3_base::vtable!(advisor_vtable),
			civ3_base::vtable!(advisor_part_vtable),
		);
	}

	/// Its destructor (0x004fc730): its vtables, then its sprite's and its
	/// form's.
	pub fn destruct(cx: &mut UiCx<'_>, id: WindowId) {
		set_class(
			cx,
			id,
			civ3_base::vtable!(advisor_vtable),
			civ3_base::vtable!(advisor_part_vtable),
		);
		let mut sprite = std::mem::take(&mut cx.ui.windows.part_mut::<Advisor>(id).sprite);
		sprite.destruct(cx.es);
		cx.ui.windows.part_mut::<Advisor>(id).sprite = sprite;
		Form::destruct(cx, id);
	}

	/// A left release on the word box: the advisor's next word, its sound,
	/// and the screen and the advisors' form refreshed.
	pub fn word_box_click(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) {
		if dispatch::kind(cx, id) == 6 || !on_word_box(x, y) {
			return;
		}
		sound(cx, 0x13);
		let said_at = now();
		let advisor = cx.ui.windows.part_mut::<Advisor>(id);
		advisor.said_at = said_at;
		advisor.fading = 0;
		// Its callers read the upper parts of edx, its vtable where nothing
		// below leaves another (kept.toml).
		say_next(cx, id);
		cx.ui.windows.part_mut::<Advisor>(id).fading = 0;
		dispatch::refresh(cx, id);
		let form = advisors(cx);
		window_refresh(cx, form);
	}

	/// A move: the advisors' tabs lit, and where feedback is on, its sound
	/// as the mouse comes onto the word box.
	pub fn word_box_move(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) {
		let form = advisors(cx);
		AdvisorsForm::hover_tabs(cx, form, x, y);
		if feedback_on(cx.es) == 0 || dispatch::kind(cx, id) == 6 {
			return;
		}
		let advisor = cx.ui.windows.part_mut::<Advisor>(id);
		if !on_word_box(x, y) {
			if advisor.mouse_away == 0 {
				advisor.mouse_away = -1;
			}
			return;
		}
		if advisor.mouse_away == 0 {
			return;
		}
		advisor.mouse_away = 0;
		if feedback_on(cx.es) != 0 {
			feedback_play(source_literals::str_mouseoverleft.get());
		}
	}

	/// `void paint()`, slot 0x58: the word box, the advisor's word in its
	/// fade's grey, and "More" in bold red against the box's right.
	pub fn paint(cx: &mut UiCx<'_>, id: WindowId) {
		if dispatch::kind(cx, id) == 6 {
			return;
		}
		let surface = SurfaceAt::Form(id);
		let box_sprite = cx
			.ui
			.windows
			.part::<AdvisorsForm>(advisors(cx))
			.background_sprites[9]
			.0;
		draw_sprite(cx, box_sprite, surface, 0x324, 0x6c);
		let bold = font_get(cx, 0xc, 2);
		let italic = font_get(cx, 0xc, 1);
		let plain = font_get(cx, 0xc, 0);
		cx.ui
			.windows
			.part_mut::<Form>(id)
			.surface
			.set_font(cx.es, plain, italic, bold, None);
		let advisor = cx.ui.windows.part_mut::<Advisor>(id);
		if advisor.fading == 0 {
			advisor.fade = 0;
		}
		// The fade's grey, RGB555's, with a solid colour's top bit: the
		// original asks jgl's IsRGB565 (slot 0xb4) for it and for each colour
		// after, even black, which answers 0.
		let grey = u32::from(advisor.fade as u8);
		style(
			cx,
			id,
			((grey >> 3 | 0xffe00000) << 5 | grey >> 3) << 5 | grey >> 3,
		);
		let kind = dispatch::kind(cx, id);
		let word = cx
			.ui
			.advisor_words
			.word(kind)
			.map(|word| word.view().to_vec());
		append_to_temp(cx, word.as_deref());
		let text = cx.es.temp_str.view().to_vec();
		Surface::draw_wrapped_at(cx, surface, Some(&text), 0x32c, 0x75, 0xbe);

		// "More" in bold red, against the box's right.
		style(cx, id, 0x80007c00);
		let more = font_get(cx, 0xc, 2);
		cx.ui
			.windows
			.part_mut::<Form>(id)
			.surface
			.set_font(cx.es, more, None, None, None);
		let label = civ3_game::state::labels::get(cx.gs, cx.es, label_more).map(<[u8]>::to_vec);
		append_to_temp(cx, label.as_deref());
		let text = cx.es.temp_str.view().to_vec();
		let width = Surface::text_width(cx, surface, Some(&text));
		Surface::draw_text(
			cx,
			surface,
			&text,
			0x3e6u32.wrapping_sub(width),
			0xdf,
			text.len() as i32,
		);
		let plain = font_get(cx, 0xc, 0);
		cx.ui
			.windows
			.part_mut::<Form>(id)
			.surface
			.set_font(cx.es, plain, None, None, None);
		style(cx, id, 0x80000000);
	}

	/// The word box's poll (the network's first): the word faded in steps
	/// of 50 milliseconds, and when it is whole the advisor's next word said
	/// with its sound; a word left five seconds starts fading. 1.
	pub fn poll_words(cx: &mut UiCx<'_>, id: WindowId) -> i32 {
		crate::net::poll::poll(cx);
		let (faded_at, fading) = {
			let advisor = cx.ui.windows.part::<Advisor>(id);
			(advisor.faded_at, advisor.fading)
		};
		if now().wrapping_sub(faded_at) > 0x32 && fading != 0 {
			let advisor = cx.ui.windows.part_mut::<Advisor>(id);
			let fade = advisor.fade + 0x33;
			advisor.fade = if fade > 0xff { 0xff } else { fade };
			if fade >= 0xff {
				advisor.fading = 0;
				advisor.fade = 0;
				say_next(cx, id);
				cx.ui.windows.part_mut::<Advisor>(id).said_at = now();
				sound(cx, 0x13);
				dispatch::refresh(cx, id);
				let form = advisors(cx);
				window_refresh(cx, form);
			} else {
				dispatch::refresh(cx, id);
			}
			cx.ui.windows.part_mut::<Advisor>(id).faded_at = now();
		}
		let said_at = cx.ui.windows.part::<Advisor>(id).said_at;
		if now().wrapping_sub(said_at) > 0x1388 && cx.ui.windows.part::<Advisor>(id).fading == 0 {
			let faded_at = now();
			let advisor = cx.ui.windows.part_mut::<Advisor>(id);
			advisor.fading = 1;
			advisor.faded_at = faded_at;
		}
		1
	}

	pub fn poll_jump(cx: &mut UiCx<'_>, id: WindowId) -> i32 {
		Advisor::poll_words(cx, id)
	}

	/// `uint8_t show_self()`: where it is an advisor, its sound and its
	/// next word; whether it is one.
	pub fn show_self(cx: &mut UiCx<'_>, id: WindowId) -> u8 {
		if dispatch::kind(cx, id) != 6 {
			sound(cx, 0x15);
			let said_at = now();
			let advisor = cx.ui.windows.part_mut::<Advisor>(id);
			advisor.said_at = said_at;
			advisor.fading = 0;
			say_next(cx, id);
		}
		u8::from(dispatch::kind(cx, id) != 6)
	}

	/// `void advisor_screen_made()`, slot 0x184: no word said or fading.
	pub fn advisor_screen_made(cx: &mut UiCx<'_>, id: WindowId) {
		let advisor = cx.ui.windows.part_mut::<Advisor>(id);
		advisor.said_at = 0;
		advisor.faded_at = 0;
		advisor.fade = 0;
		advisor.fading = 0;
	}

	/// `void delete_instance(uint32_t)`, slot 0x0: its destructor, which only
	/// ends its sprite and its form, and its storage freed for flag 1.
	pub fn delete_instance(cx: &mut UiCx<'_>, id: WindowId, flags: u32) {
		Advisor::destruct(cx, id);
		if flags & 1 != 0 {
			cx.ui.windows.free(cx.es, id);
		}
	}

	/// `void delete_owned(uint32_t)`: the same from its surface's vtable.
	pub fn delete_owned(cx: &mut UiCx<'_>, id: WindowId, flags: u32) {
		Advisor::delete_instance(cx, id, flags);
	}
}

/// A solid colour of the surface's first style, without a shadow.
fn style(cx: &mut UiCx<'_>, id: WindowId, colour: u32) {
	cx.ui
		.windows
		.part_mut::<Form>(id)
		.surface
		.set_style0(colour, !0u32, 2, 2);
}

/// The temporary text emptied and made `text` (to its NUL; none for a null
/// text, which the original's copy would fault on).
fn append_to_temp(cx: &mut UiCx<'_>, text: Option<&[u8]>) {
	cx.es.temp_str.data_mut()[0] = 0;
	cx.es.temp_str.assign(text.unwrap_or_default());
}

pub fn advisor_may_close(cx: &mut UiCx<'_>, window: WindowId) -> bool {
	true
}

pub fn slot_answers_yes(cx: &mut UiCx<'_>, window: WindowId) -> bool {
	true
}

/// The slot that many classes share that answers no.
pub fn slot_answers_no(cx: &mut UiCx<'_>, window: WindowId) -> bool {
	false
}

/// The slot of a screen that is no advisor: 6.
pub fn screen_no_advisor(cx: &mut UiCx<'_>, window: WindowId) -> i32 {
	6
}

#[cfg(test)]
mod advisor_checks;
