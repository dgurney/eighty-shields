//! The advisors' base class (`crate::advisor_base`): its word box, which
//! fades, its constructor and destructor, and the slots that many classes
//! share.

use civ3_base::Vtable;
use civ3_core::timer;
use civ3_engine::pcx::{Buffer, BufferClass};
use civ3_engine::regions::WindowId;
use civ3_game::audio_policy::play_civ_sound;

use crate::advisor_base::AdvisorChild;
use crate::advisors::AdvisorAi;
use crate::advisors_form::AdvisorWindow;
use crate::controls::button_input::draw_sprite;
use crate::controls::ui_styles::font_get;
use crate::controls::window::window_redraw;
use crate::dispatch;
use crate::engine::form::{GraphicWindow, SurfaceAt};
use crate::engine::text::text_alignment::SurfaceTextAlignment;
use crate::engine::text::text_flow::SurfaceTextFlow;
use crate::engine::text::text_markup::SurfaceTextMarkup;
use crate::main_screen::Console;
use crate::state::UiCx;

pub(crate) mod source_literals {
	civ3_base::string!(pub STR_MOUSEOVERLEFT = b"mouseoverleft");
}

/// "More"
const LABEL_MORE: u32 = 0x4a0;

fn now() -> u32 {
	timer::milliseconds()
}

fn on_word_box(x: i32, y: i32) -> bool {
	(0x32c..=0x3ea).contains(&x) && (0x75..=0xef).contains(&y)
}

fn say_next(cx: &mut UiCx<'_>, id: WindowId) {
	let advisor = dispatch::advisor_type(cx, id);
	AdvisorAi::next_message(cx, advisor);
}

/// The screen's player (the main screen's).
pub(crate) fn screen_player(cx: &UiCx<'_>) -> i32 {
	cx.ui
		.windows
		.part::<Console>(cx.ui.console.id)
		.screen_player
}

/// A window's class's vtables: its own and its form's surface's, which its
/// constructors and destructors write.
pub(crate) fn set_class(cx: &mut UiCx<'_>, id: WindowId, vtable: Vtable, part: Vtable) {
	cx.ui.windows.window_mut(id).vtable = vtable;
	cx.ui
		.windows
		.part_mut::<GraphicWindow>(id)
		.surface
		.buffer_vtable = BufferClass {
		vtable: part,
		owner_window: Some(id),
	};
}

/// An interface sound effect.
pub(crate) fn sound(cx: &mut UiCx<'_>, effect: u32) {
	play_civ_sound(&mut cx.rules(), effect);
}

/// The advisors' form.
pub(crate) fn advisors(cx: &UiCx<'_>) -> WindowId {
	cx.ui.advisors.id
}

impl AdvisorAi {
	/// An advisor's word, none for advisor 6.
	pub fn message(&self, advisor: i32) -> Option<&civ3_base::FixedString<0x100>> {
		if advisor == 6 {
			None
		} else {
			Some(&self.messages[advisor as usize])
		}
	}
}

impl AdvisorChild {
	/// Its constructor: its form's, its sprite's, then its vtables.
	pub fn construct(cx: &mut UiCx<'_>, id: WindowId) {
		GraphicWindow::construct(cx, id);
		cx.ui.windows.part_mut::<AdvisorChild>(id).sprite = civ3_engine::flc::Sprite::new();
		set_class(
			cx,
			id,
			civ3_base::vtable!(ADVISOR_CHILD_VTABLE),
			civ3_base::vtable!(ADVISOR_CHILD_PART_VTABLE),
		);
	}

	/// Its destructor (0x004fc730): its vtables, then its sprite's and its
	/// form's.
	pub fn destruct(cx: &mut UiCx<'_>, id: WindowId) {
		set_class(
			cx,
			id,
			civ3_base::vtable!(ADVISOR_CHILD_VTABLE),
			civ3_base::vtable!(ADVISOR_CHILD_PART_VTABLE),
		);
		let mut sprite = std::mem::take(&mut cx.ui.windows.part_mut::<AdvisorChild>(id).sprite);
		sprite.destruct(cx.es);
		cx.ui.windows.part_mut::<AdvisorChild>(id).sprite = sprite;
		GraphicWindow::destruct(cx, id);
	}

	/// A left release on the word box: the advisor's next word, its sound,
	/// and the screen and the advisors' form refreshed.
	pub fn word_box_click(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) {
		if dispatch::advisor_type(cx, id) == 6 || !on_word_box(x, y) {
			return;
		}
		sound(cx, 0x13);
		let said_at = now();
		let advisor = cx.ui.windows.part_mut::<AdvisorChild>(id);
		advisor.said_at = said_at;
		advisor.fading = 0;
		// Its callers read the upper parts of edx, its vtable where nothing
		// below leaves another (kept.toml).
		say_next(cx, id);
		cx.ui.windows.part_mut::<AdvisorChild>(id).fading = 0;
		dispatch::redraw(cx, id);
		let form = advisors(cx);
		window_redraw(cx, form);
	}

	/// A move: the advisors' tabs lit. The original's sound as the mouse
	/// comes onto the word box is force feedback's, which the remaster has
	/// none of.
	pub fn word_box_move(cx: &mut UiCx<'_>, x: i32, y: i32) {
		let form = advisors(cx);
		AdvisorWindow::hover_tabs(cx, form, x, y);
	}

	/// `void on_redraw()`, slot 0x58: the word box, the advisor's word in its
	/// fade's grey, and "More" in italic red against the box's right.
	pub fn on_redraw(cx: &mut UiCx<'_>, id: WindowId) {
		if dispatch::advisor_type(cx, id) == 6 {
			return;
		}
		let surface = SurfaceAt::Form(id);
		let box_sprite = cx
			.ui
			.windows
			.part::<AdvisorWindow>(advisors(cx))
			.background_sprites[9]
			.0;
		draw_sprite(cx, box_sprite, surface, 0x324, 0x6c);
		let italic = font_get(cx, 0xc, 2);
		let bold = font_get(cx, 0xc, 1);
		let plain = font_get(cx, 0xc, 0);
		cx.ui
			.windows
			.part_mut::<GraphicWindow>(id)
			.surface
			.set_font(cx.es, plain, bold, italic, None);
		let advisor = cx.ui.windows.part_mut::<AdvisorChild>(id);
		if advisor.fading == 0 {
			advisor.fade = 0;
		}
		// The fade's grey, RGB555's, with a solid colour's top bit: the
		// original asks `JGLSys::screen_mask` (slot 0xb4) for it and for each colour
		// after, even black, which answers 0.
		let grey = u32::from(advisor.fade as u8);
		style(
			cx,
			id,
			((grey >> 3 | 0xffe00000) << 5 | grey >> 3) << 5 | grey >> 3,
		);
		let kind = dispatch::advisor_type(cx, id);
		let word = cx
			.ui
			.advisor_ai
			.message(kind)
			.map(|word| word.view().to_vec());
		append_to_temp(cx, word.as_deref());
		let text = cx.es.temp_str.view().to_vec();
		Buffer::draw_wrapped_at(cx, surface, Some(&text), 0x32c, 0x75, 0xbe);

		// "More" in italic red, against the box's right.
		style(cx, id, 0x80007c00);
		let more = font_get(cx, 0xc, 2);
		cx.ui
			.windows
			.part_mut::<GraphicWindow>(id)
			.surface
			.set_font(cx.es, more, None, None, None);
		let label = civ3_game::state::labels::get(cx.gs, cx.es, LABEL_MORE).map(<[u8]>::to_vec);
		append_to_temp(cx, label.as_deref());
		let text = cx.es.temp_str.view().to_vec();
		let width = Buffer::text_width(cx, surface, Some(&text));
		Buffer::draw_text(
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
			.part_mut::<GraphicWindow>(id)
			.surface
			.set_font(cx.es, plain, None, None, None);
		style(cx, id, 0x80000000);
	}

	/// The word box's poll (the network's first): the word faded in steps
	/// of 50 milliseconds, and when it is whole the advisor's next word said
	/// with its sound; a word left five seconds starts fading.
	pub fn poll_words(cx: &mut UiCx<'_>, id: WindowId) {
		crate::net::poll::poll(cx);
		let (faded_at, fading) = {
			let advisor = cx.ui.windows.part::<AdvisorChild>(id);
			(advisor.faded_at, advisor.fading)
		};
		if now().wrapping_sub(faded_at) > 0x32 && fading != 0 {
			let advisor = cx.ui.windows.part_mut::<AdvisorChild>(id);
			let fade = advisor.fade + 0x33;
			advisor.fade = fade.min(0xff);
			if fade >= 0xff {
				advisor.fading = 0;
				advisor.fade = 0;
				say_next(cx, id);
				cx.ui.windows.part_mut::<AdvisorChild>(id).said_at = now();
				sound(cx, 0x13);
				dispatch::redraw(cx, id);
				let form = advisors(cx);
				window_redraw(cx, form);
			} else {
				dispatch::redraw(cx, id);
			}
			cx.ui.windows.part_mut::<AdvisorChild>(id).faded_at = now();
		}
		let said_at = cx.ui.windows.part::<AdvisorChild>(id).said_at;
		if now().wrapping_sub(said_at) > 0x1388
			&& cx.ui.windows.part::<AdvisorChild>(id).fading == 0
		{
			let faded_at = now();
			let advisor = cx.ui.windows.part_mut::<AdvisorChild>(id);
			advisor.fading = 1;
			advisor.faded_at = faded_at;
		}
	}

	/// The word box's poll as a slot's result: 1.
	pub fn poll_jump(cx: &mut UiCx<'_>, id: WindowId) -> i32 {
		AdvisorChild::poll_words(cx, id);
		1
	}

	/// `uint8_t on_advisor_show()`: where it is an advisor, its sound and its
	/// next word; whether it is one.
	pub fn on_advisor_show(cx: &mut UiCx<'_>, id: WindowId) -> u8 {
		if dispatch::advisor_type(cx, id) != 6 {
			sound(cx, 0x15);
			let said_at = now();
			let advisor = cx.ui.windows.part_mut::<AdvisorChild>(id);
			advisor.said_at = said_at;
			advisor.fading = 0;
			say_next(cx, id);
		}
		u8::from(dispatch::advisor_type(cx, id) != 6)
	}

	/// `void on_advisor_init()`, slot 0x184: no word said or fading.
	pub fn on_advisor_init(cx: &mut UiCx<'_>, id: WindowId) {
		let advisor = cx.ui.windows.part_mut::<AdvisorChild>(id);
		advisor.said_at = 0;
		advisor.faded_at = 0;
		advisor.fade = 0;
		advisor.fading = 0;
	}

	/// `void delete_instance(uint32_t)`, slot 0x0: its destructor, which only
	/// ends its sprite and its form, and its storage freed where `free`.
	pub fn delete_instance(cx: &mut UiCx<'_>, id: WindowId, free: bool) {
		AdvisorChild::destruct(cx, id);
		if free {
			cx.ui.windows.free(cx.es, id);
		}
	}

	/// `void delete_owned(uint32_t)`: the same from its surface's vtable.
	pub fn delete_owned(cx: &mut UiCx<'_>, id: WindowId, free: bool) {
		AdvisorChild::delete_instance(cx, id, free);
	}
}

/// A solid colour of the surface's first style, without a shadow.
fn style(cx: &mut UiCx<'_>, id: WindowId, colour: u32) {
	cx.ui
		.windows
		.part_mut::<GraphicWindow>(id)
		.surface
		.set_text_color(colour, !0u32, 2, 2);
}

/// The temporary text emptied and made `text` (to its NUL; none for a null
/// text, which the original's copy would fault on).
fn append_to_temp(cx: &mut UiCx<'_>, text: Option<&[u8]>) {
	cx.es.temp_str.data_mut()[0] = 0;
	cx.es.temp_str.assign(text.unwrap_or_default());
}

/// The slot of a screen that is no advisor: 6.
pub fn screen_no_advisor() -> i32 {
	6
}

#[cfg(test)]
mod advisor_checks;
