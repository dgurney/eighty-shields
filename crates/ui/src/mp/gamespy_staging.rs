//! GameSpy's staging room as far as its object's making and end, and its
//! pickers'.

use civ3_engine::regions::WindowId;

use crate::controls::FlatButton;
use crate::engine::form::GraphicWindow;
use crate::engine::window::window_statics::{ExitDestroyer, at_exit};
use crate::gamespy_staging::NetStagingWindow;
use crate::mp::set_vtables;
use crate::picker::{ComboBox, ComboBoxClass, ComboBoxRef};
use crate::scroll_bar::ScrollBar;
use crate::state::UiCx;
use crate::text_field::EditBox;

fn reset_picker_index(cx: &mut UiCx<'_>, picker: ComboBoxRef) {
	match &mut cx.ui.windows.pickers[picker].class {
		ComboBoxClass::NetStagingComboBox(p) => p.picker_index = 0,
		_ => unreachable!("a staging room's picker"),
	}
}

impl crate::gamespy_staging::NetStagingComboBox {
	/// Its constructor (0x00496880): the picker's, its class's vtable and
	/// its index cleared.
	pub fn construct(cx: &mut UiCx<'_>, picker: ComboBoxRef) {
		ComboBox::construct(cx, picker);
		cx.ui.windows.pickers[picker].picker.vtable =
			civ3_base::vtable!(NET_STAGING_COMBO_BOX_VTABLE);
		reset_picker_index(cx, picker);
	}

	/// Its destructor (0x004968a0): its vtable and its index cleared, then the
	/// picker's.
	pub fn destruct(cx: &mut UiCx<'_>, picker: ComboBoxRef) {
		cx.ui.windows.pickers[picker].picker.vtable =
			civ3_base::vtable!(NET_STAGING_COMBO_BOX_VTABLE);
		reset_picker_index(cx, picker);
		ComboBox::destruct(cx, picker);
	}
}

fn vtables(cx: &mut UiCx<'_>, id: WindowId) {
	set_vtables(
		cx,
		id,
		civ3_base::vtable!(NET_STAGING_WINDOW_VTABLE),
		civ3_base::vtable!(NET_STAGING_WINDOW_SURFACE_VTABLE),
	);
}

/// Its members, in the order of their places.
struct Members {
	button: WindowId,
	pickers: [ComboBoxRef; 2],
	chat_field: WindowId,
	scroll: WindowId,
	buttons: [WindowId; 8],
}

fn members(cx: &UiCx<'_>, id: WindowId) -> Members {
	let staging = cx.ui.windows.part::<NetStagingWindow>(id);
	Members {
		button: staging.button.id,
		pickers: staging.pickers.map(|p| p.picker),
		chat_field: staging.chat_field.id,
		scroll: staging.scroll.id,
		buttons: staging.buttons.map(|b| b.id),
	}
}

impl NetStagingWindow {
	/// The constructor (0x00496740): its form's, its buttons', its
	/// sprites', its pickers', its chat's field and its scroll bar, then its
	/// vtables.
	pub fn construct(cx: &mut UiCx<'_>, id: WindowId) {
		GraphicWindow::construct(cx, id);
		let m = members(cx, id);
		FlatButton::construct(cx, m.button);
		let staging = cx.ui.windows.part_mut::<NetStagingWindow>(id);
		for sprite in std::iter::once(&mut staging.sprite_c48)
			.chain(&mut staging.sprites_c74)
			.chain(&mut staging.sprites_cf8)
			.chain(&mut staging.sprites_d7c)
			.chain(std::iter::once(&mut staging.sprite_e00))
		{
			*sprite = civ3_engine::flc::Sprite::new();
		}
		for picker in m.pickers {
			crate::gamespy_staging::NetStagingComboBox::construct(cx, picker);
		}
		EditBox::construct(cx, m.chat_field);
		ScrollBar::construct(cx, m.scroll);
		for button in m.buttons {
			FlatButton::construct(cx, button);
		}
		vtables(cx, id);
	}

	/// The destructor (0x004968e0): the same, back.
	pub fn destruct(cx: &mut UiCx<'_>, id: WindowId) {
		vtables(cx, id);
		let m = members(cx, id);
		for button in m.buttons.into_iter().rev() {
			FlatButton::destruct(cx, button);
		}
		ScrollBar::destruct(cx, m.scroll);
		EditBox::destruct(cx, m.chat_field);
		for picker in m.pickers.into_iter().rev() {
			crate::gamespy_staging::NetStagingComboBox::destruct(cx, picker);
		}
		let es = &mut *cx.es;
		let staging = cx.ui.windows.part_mut::<NetStagingWindow>(id);
		staging.sprite_e00.destruct(es);
		for sprite in staging
			.sprites_d7c
			.iter_mut()
			.rev()
			.chain(staging.sprites_cf8.iter_mut().rev())
			.chain(staging.sprites_c74.iter_mut().rev())
		{
			sprite.destruct(es);
		}
		staging.sprite_c48.destruct(es);
		FlatButton::destruct(cx, m.button);
		GraphicWindow::destruct(cx, id);
	}

	/// The deleting destructor (its vtable's slot 0, 0x004968c0): the
	/// destructor, and the storage freed where `flags` has 1.
	pub fn delete_instance(cx: &mut UiCx<'_>, id: WindowId, free: bool) {
		NetStagingWindow::destruct(cx, id);
		if free {
			cx.ui.windows.free(cx.es, id);
		}
	}

	/// The same from its surface's (0x004997e0).
	pub fn delete_owned(cx: &mut UiCx<'_>, id: WindowId, free: bool) {
		NetStagingWindow::delete_instance(cx, id, free);
	}
}

/// The static constructor (0x00496720) of the global: the constructor, and
/// atexit given its destructor (0x00496b70), whose result it returns.
pub fn gamespy_staging_static_initialize(cx: &mut UiCx<'_>) {
	let id = cx.ui.net_staging_window.id;
	NetStagingWindow::construct(cx, id);
	at_exit(cx, ExitDestroyer::NetStagingWindowStaticDestroy);
}

pub fn gamespy_staging_static_destroy(cx: &mut UiCx<'_>) {
	let id = cx.ui.net_staging_window.id;
	NetStagingWindow::destruct(cx, id);
}
