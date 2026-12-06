//! GameSpy's staging room as far as its object's making and end, and its
//! pickers'.

use civ3_engine::regions::WindowId;

use crate::controls::Button;
use crate::engine::form::Form;
use crate::engine::window::window_statics::{ExitDestroyer, at_exit};
use crate::gamespy_staging::GamespyStaging;
use crate::mp::set_vtables;
use crate::picker::{Picker, PickerClass, PickerRef};
use crate::scroll_bar::ScrollBar;
use crate::state::UiCx;
use crate::text_field::TextField;

fn set_unknown(cx: &mut UiCx<'_>, picker: PickerRef) {
	match &mut cx.ui.windows.pickers[picker].class {
		PickerClass::GamespyPicker(p) => p.unknown_34bc = 0,
		_ => unreachable!("a staging room's picker"),
	}
}

impl crate::gamespy_staging::GamespyPicker {
	/// Its constructor (0x00496880): the picker's, its class's vtable and
	/// its dword 0.
	pub fn construct(cx: &mut UiCx<'_>, picker: PickerRef) {
		Picker::construct(cx, picker);
		cx.ui.windows.pickers[picker].picker.vtable = civ3_base::vtable!(gamespy_picker_vtable);
		set_unknown(cx, picker);
	}

	/// Its destructor (0x004968a0): its vtable and its dword 0, then the
	/// picker's.
	pub fn destruct(cx: &mut UiCx<'_>, picker: PickerRef) {
		cx.ui.windows.pickers[picker].picker.vtable = civ3_base::vtable!(gamespy_picker_vtable);
		set_unknown(cx, picker);
		Picker::destruct(cx, picker);
	}
}

fn vtables(cx: &mut UiCx<'_>, id: WindowId) {
	set_vtables(
		cx,
		id,
		civ3_base::vtable!(gamespy_staging_vtable),
		civ3_base::vtable!(gamespy_staging_surface_vtable),
	);
}

/// Its members, in the order of their places.
struct Members {
	button: WindowId,
	pickers: [PickerRef; 2],
	chat_field: WindowId,
	scroll: WindowId,
	buttons: [WindowId; 8],
}

fn members(cx: &UiCx<'_>, id: WindowId) -> Members {
	let s = cx.ui.windows.part::<GamespyStaging>(id);
	Members {
		button: s.button.id,
		pickers: s.pickers.map(|p| p.picker),
		chat_field: s.chat_field.id,
		scroll: s.scroll.id,
		buttons: s.buttons.map(|b| b.id),
	}
}

impl GamespyStaging {
	/// The constructor (0x00496740): its form's, its buttons', its
	/// sprites', its pickers', its chat's field and its scroll bar, then its
	/// vtables.
	pub fn construct(cx: &mut UiCx<'_>, id: WindowId) {
		Form::construct(cx, id);
		let m = members(cx, id);
		Button::construct(cx, m.button);
		let s = cx.ui.windows.part_mut::<GamespyStaging>(id);
		for sprite in std::iter::once(&mut s.sprite_c48)
			.chain(&mut s.sprites_c74)
			.chain(&mut s.sprites_cf8)
			.chain(&mut s.sprites_d7c)
			.chain(std::iter::once(&mut s.sprite_e00))
		{
			*sprite = civ3_engine::flc::Sprite::new();
		}
		for picker in m.pickers {
			crate::gamespy_staging::GamespyPicker::construct(cx, picker);
		}
		TextField::construct(cx, m.chat_field);
		ScrollBar::construct(cx, m.scroll);
		for button in m.buttons {
			Button::construct(cx, button);
		}
		vtables(cx, id);
	}

	/// The destructor (0x004968e0): the same, back.
	pub fn destruct(cx: &mut UiCx<'_>, id: WindowId) {
		vtables(cx, id);
		let m = members(cx, id);
		for button in m.buttons.into_iter().rev() {
			Button::destruct(cx, button);
		}
		ScrollBar::destruct(cx, m.scroll);
		TextField::destruct(cx, m.chat_field);
		for picker in m.pickers.into_iter().rev() {
			crate::gamespy_staging::GamespyPicker::destruct(cx, picker);
		}
		let es = &mut *cx.es;
		let s = cx.ui.windows.part_mut::<GamespyStaging>(id);
		s.sprite_e00.destruct(es);
		for sprite in s
			.sprites_d7c
			.iter_mut()
			.rev()
			.chain(s.sprites_cf8.iter_mut().rev())
			.chain(s.sprites_c74.iter_mut().rev())
		{
			sprite.destruct(es);
		}
		s.sprite_c48.destruct(es);
		Button::destruct(cx, m.button);
		Form::destruct(cx, id);
	}

	/// The deleting destructor (its vtable's slot 0, 0x004968c0): the
	/// destructor, and the storage freed where `flags` has 1.
	pub fn delete_instance(cx: &mut UiCx<'_>, id: WindowId, flags: u32) {
		GamespyStaging::destruct(cx, id);
		if flags & 1 != 0 {
			cx.ui.windows.free(cx.es, id);
		}
	}

	/// The same from its surface's (0x004997e0).
	pub fn delete_owned(cx: &mut UiCx<'_>, id: WindowId, flags: u32) {
		GamespyStaging::delete_instance(cx, id, flags);
	}
}

/// The static constructor (0x00496720) of the global: the constructor, and
/// atexit given its destructor (0x00496b70), whose result it returns.
pub fn gamespy_staging_static_initialize(cx: &mut UiCx<'_>) -> i32 {
	let id = cx.ui.gamespy_staging.id;
	GamespyStaging::construct(cx, id);
	at_exit(cx, ExitDestroyer::gamespy_staging_static_destroy) as i32
}

pub fn gamespy_staging_static_destroy(cx: &mut UiCx<'_>) {
	let id = cx.ui.gamespy_staging.id;
	GamespyStaging::destruct(cx, id);
}
