//! The popups' destructors and deleting destructors, the game popup's
//! constructor, and the map's centring on a city that a script asks for.

use civ3_base::crt::scan::{Text, decimal};
use civ3_engine::pcx::SurfaceClass;
use civ3_engine::regions::WindowId;
use civ3_game::state::player;

use crate::engine::form::Form;
use crate::main_screen::MainScreen;
use crate::popup::popup_setters::popup;
use crate::popup::{GamePopup, Popup, PopupChoices};
use crate::state::UiCx;

impl Popup {
	/// (0x00425a60) The destructor: the reset, then its members' and its
	/// form's destructors.
	pub fn destruct(cx: &mut UiCx<'_>, id: WindowId) {
		Popup::set_class_identity(cx, id);
		Popup::reset_popup(cx, id);
		let graphics = cx.es.window_graphics();
		cx.engine(|calls, ui| {
			ui.windows
				.part_mut::<Popup>(id)
				.table
				.destruct(graphics, calls)
		});
		let choices = popup(cx, id).choices_id();
		PopupChoices::destruct(cx, choices);
		for texts in [true, false] {
			let p = popup(cx, id);
			let mut list = std::mem::take(if texts {
				&mut p.texts
			} else {
				&mut p.script_button_labels
			});
			list.destruct(cx.es);
			let p = popup(cx, id);
			*(if texts {
				&mut p.texts
			} else {
				&mut p.script_button_labels
			}) = list;
		}
		let picture = popup(cx, id).picture_sprite.0;
		let mut lent = std::mem::take(&mut cx.es.sprites[picture]);
		lent.destruct(cx.es);
		cx.es.sprites[picture] = lent;
		let (ok, cancel) = {
			let p = popup(cx, id);
			(p.ok_button.id, p.cancel_button.id)
		};
		crate::controls::Button::destruct(cx, cancel);
		crate::controls::Button::destruct(cx, ok);
		let arena = popup(cx, id).choices_arena.0;
		cx.es.arenas[arena].destruct();
		Form::destruct(cx, id);
	}

	/// The popup's vtables, as its destructor writes them.
	pub(crate) fn set_class_identity(cx: &mut UiCx<'_>, id: WindowId) {
		cx.ui.windows.window_mut(id).vtable = civ3_base::vtable!(popup_base_vtable);
		cx.ui.windows.part_mut::<Form>(id).surface.surface_vtable = SurfaceClass {
			vtable: civ3_base::vtable!(popup_part_base_vtable),
			owner_window: Some(id),
		};
	}

	/// `void delete_instance(uint32_t)`, slot 0x0.
	pub fn delete_instance(cx: &mut UiCx<'_>, id: WindowId, flags: u32) {
		Popup::destruct(cx, id);
		if flags & 1 != 0 {
			cx.ui.windows.free(cx.es, id);
		}
	}

	/// `void delete_owned(uint32_t)`: its surface's deleting destructor, of
	/// the popup the surface belongs to.
	pub fn delete_owned(cx: &mut UiCx<'_>, id: WindowId, flags: u32) {
		Popup::delete_instance(cx, id, flags);
	}
}

impl GamePopup {
	/// The game's popup: the popup's, its head's form, and no advisor.
	pub fn construct(cx: &mut UiCx<'_>, id: WindowId) {
		Popup::construct(cx, id);
		let head = cx.ui.windows.part::<GamePopup>(id).head.id;
		Form::construct(cx, head);
		GamePopup::set_class(cx, id);
		cx.ui.windows.part_mut::<GamePopup>(id).with_advisor = 0;
	}

	fn set_class(cx: &mut UiCx<'_>, id: WindowId) {
		cx.ui.windows.window_mut(id).vtable = civ3_base::vtable!(popup_vtable);
		cx.ui.windows.part_mut::<Form>(id).surface.surface_vtable = SurfaceClass {
			vtable: civ3_base::vtable!(popup_part_vtable),
			owner_window: Some(id),
		};
	}

	/// Its destructor: its head's form's, then the popup's.
	pub fn destruct(cx: &mut UiCx<'_>, id: WindowId) {
		GamePopup::set_class(cx, id);
		let head = cx.ui.windows.part::<GamePopup>(id).head.id;
		Form::destruct(cx, head);
		Popup::destruct(cx, id);
	}

	/// `void delete_instance(uint32_t)`, slot 0x0.
	pub fn delete_instance(cx: &mut UiCx<'_>, id: WindowId, flags: u32) {
		GamePopup::destruct(cx, id);
		if flags & 1 != 0 {
			cx.ui.windows.free(cx.es, id);
		}
	}

	/// `void delete_owned(uint32_t)`.
	pub fn delete_owned(cx: &mut UiCx<'_>, id: WindowId, flags: u32) {
		GamePopup::delete_instance(cx, id, flags);
	}

	/// "map_center <n>": the map centred on an explored city whose name is
	/// entered_text[n]. A number that does not parse does nothing, where
	/// the original reads an unset local; a number past the entered texts
	/// names none.
	pub fn center_on_city(cx: &mut UiCx<'_>, id: WindowId, number: &[u8]) {
		let _ = id;
		let mut n = 0;
		if !decimal(&mut Text::new(number), &mut n).converted {
			return;
		}
		let Some(wanted) = usize::try_from(n)
			.ok()
			.and_then(|n| cx.es.entered_text.get(n))
		else {
			return;
		};
		let wanted = wanted.view().to_vec();
		let screen = cx.ui.main_screen.id;
		let last = cx.gs.city_list.last;
		for city_id in 0..=last {
			let Some(city) = cx.gs.city_list.object(city_id) else {
				continue;
			};
			let city = &cx.gs.cities[city];
			if city.name.view() != wanted.as_slice() {
				continue;
			}
			let (x, y) = (city.x, city.y);
			let map = &cx.gs.scenario.map;
			let index = ((map.width >> 1) as u32)
				.wrapping_mul(u32::from(y as u16))
				.wrapping_add(u32::from(x as u16) >> 1)
				& 0xffff;
			let tile = map.tile(cx.gs, index as i32);
			let screen_player = cx.ui.windows.part::<MainScreen>(screen).screen_player;
			let player_id = player(cx.gs, screen_player as u32).id;
			if cx.gs.tiles[tile].explored & (1u32 << (player_id as u32 & 31)) != 0 {
				MainScreen::center_on(cx, screen, i32::from(x), i32::from(y), 0, 0, 0);
			}
		}
	}
}

/// A slot of the popups that answers 0.
pub fn popup_slot_1ac(unused_self: u32, unused_arg_0: u32) -> u32 {
	let _ = (unused_self, unused_arg_0);
	0
}
