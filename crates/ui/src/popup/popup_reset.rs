//! The popup's reset and the start of its filling: every popup the game
//! shows is reset to its defaults (those of the image and of the
//! start-up's setters) and its lists emptied, then told what kind of
//! choices it has and in which arena they are made. The original inlines
//! the name lists' clears.

use civ3_engine::regions::WindowId;
use civ3_engine::ui::map::regions::region_map_reset;
use civ3_engine::ui::name_list::NameList;
use civ3_game::net::multiplayer::is_multiplayer;

use crate::check_box::CheckBoxState;
use crate::choice_grid::ChoiceGridState;
use crate::engine::form::{Form, Window};
use crate::list_box::{ListBox, ListBoxBase};
use crate::popup::popup_setters::{choices_part, popup};
use crate::popup::{Popup, PopupChoices, PopupSound};
use crate::radio_list::RadioListState;
use crate::state::UiCx;
use crate::text_field_group::TextFieldGroupState;

const OWNER_SIZE_FLAGS: u32 = ListBoxBase::FIXED_HEIGHT | ListBoxBase::FIXED_WIDTH;

/// The popup shown in its owner: its choices' height and spacing and its
/// place the owner's, its choices' flags 1 and 2 set.
fn place_in_owner(cx: &mut UiCx<'_>, id: WindowId) {
	let p = popup(cx, id);
	let (w, h, x, y) = (p.owner_width, p.owner_height, p.owner_x, p.owner_y);
	Popup::set_choice_height(cx, id, w);
	Popup::set_choice_spacing(cx, id, h);
	Popup::set_position(cx, id, x, y);
	choices_part(cx, id).flags |= OWNER_SIZE_FLAGS;
}

/// The name list's inlined clear (NameList::clear_inline): its names
/// freed, its index 0.
fn clear_inline(cx: &mut UiCx<'_>, list: &mut NameList) {
	list.clear_names(cx.es);
	list.list.index = 0;
}

/// The look that a popup whose byte 0x574 is set keeps (its fonts, its
/// text's and its buttons' styles and settings, and three words of its
/// sprite's), as the image and the start-up's setters left them.
fn reset_look(cx: &mut UiCx<'_>, id: WindowId) {
	let defaults = cx.ui.popup_defaults;
	let fonts = cx.ui.popup_fonts;
	let button_fonts = cx.ui.popup_button_fonts;
	let button_settings = cx.ui.popup_button_settings;
	let popup_13dc = cx.ui.popup_13dc;
	let p = popup(cx, id);
	// The second word from the first's place, unlike the constructor's.
	p.unknown_1fdc[0] = defaults.unknown_1fdc[0];
	p.unknown_1fdc[1] = defaults.unknown_1fdc[0];
	p.unknown_1fdc[2] = defaults.unknown_1fdc[2];
	for k in 0..4 {
		p.fonts[k] = fonts[k];
		p.text_colors[k] = defaults.text_colors[k];
		p.shadow_colors[k] = defaults.text_shadow_colors[k];
		p.shadow_dx[k] = defaults.text_shadow_dx[k];
		p.shadow_dy[k] = defaults.text_shadow_dy[k];
	}
	p.unknown_2038 = [None; 3];
	for k in 0..3 {
		p.button_fonts[k] = button_fonts[k];
		p.button_text_colors[k] = defaults.button_text_colors[k].value;
		p.button_shadow_colors[k] = defaults.button_shadow_colors[k];
		p.button_shadow_dx[k] = defaults.button_shadow_dx[k];
		p.button_shadow_dy[k] = defaults.button_shadow_dy[k];
	}
	p.button_settings[..3].copy_from_slice(&defaults.button_settings);
	p.button_settings[3] = button_settings[0];
	p.button_settings[4] = button_settings[1];
	for k in (0..3).rev() {
		p.unknown_13dc[k] = popup_13dc[k];
	}
}

impl Popup {
	/// The reset, which the popups' destructors and popup_begin call: its
	/// own texts freed, its members and lists emptied, its buttons and place
	/// reset and its look and owner the defaults'. A popup whose byte 0x574
	/// is set keeps its sprite and its look.
	pub fn reset_popup(cx: &mut UiCx<'_>, id: WindowId) {
		crate::dispatch::reset_contents(cx, id);
		let style = cx.ui.popup_style;
		let hook = cx.gs.popup_choices_hook;
		let shown = PopupSound::from_bytes(&cx.gs.popup_choices_shown.0);
		let hidden = PopupSound::from_bytes(&cx.ui.popup_choices_hidden);
		let art = cx.ui.popup_button_art.clone();
		let images = cx.ui.popup_button_images;
		let p = popup(cx, id);
		p.style = style;
		p.choices_hook = hook;
		p.choices_shown = shown;
		p.choices_hidden = hidden;
		p.ok_text = None;
		p.cancel_text = None;
		p.ok_tooltip = None;
		p.cancel_tooltip = None;
		p.frame = Some(id);
		p.button_art.state_fills = art.state_fills;
		p.button_art.piece_sprites = art.piece_sprites;
		p.ok_pictures = images[0];
		p.cancel_pictures = images[1];
		let choices = p.choices_id();
		ListBox::clear(cx, choices);
		CheckBoxState::reset_control(cx, choices);
		RadioListState::reset_list(cx, choices);
		ChoiceGridState::reset_control(cx, choices);
		TextFieldGroupState::reset_fields(cx, choices);
		Form::reset_form(cx, id);
		popup(cx, id).script_button_count = 0;
		let keep_look = popup(cx, id).unknown_574 != 0;
		if !keep_look {
			let picture = popup(cx, id).picture_sprite.0;
			let mut lent = std::mem::take(&mut cx.es.sprites[picture]);
			lent.release(cx.es);
			cx.es.sprites[picture] = lent;
			let p = popup(cx, id);
			p.picture = None;
			p.unknown_13d8 = None;
		}
		let p = popup(cx, id);
		p.result = 0;
		p.preset = -1;
		p.title = None;
		p.unknown_1460 = 0;
		p.text_style = -1;
		let (ok, cancel) = (p.ok_button.id, p.cancel_button.id);
		crate::dispatch::reset(cx, ok);
		crate::dispatch::reset(cx, cancel);
		for texts in [true, false] {
			let mut list = std::mem::take(if texts {
				&mut popup(cx, id).texts
			} else {
				&mut popup(cx, id).script_button_labels
			});
			clear_inline(cx, &mut list);
			*(if texts {
				&mut popup(cx, id).texts
			} else {
				&mut popup(cx, id).script_button_labels
			}) = list;
		}
		for k in 0..8 {
			if let Some(button) = popup(cx, id).choice_buttons[k] {
				crate::dispatch::delete_instance(cx, button, 1);
				popup(cx, id).choice_buttons[k] = None;
			}
		}
		let margins = cx.ui.popup_text_margins;
		let text_flags = cx.ui.popup_text_flags;
		let p = popup(cx, id);
		// The last two the other way round, as in the constructor.
		for k in 0..4 {
			p.text_margins[k] = margins[if k < 2 { k } else { 5 - k }];
		}
		p.text_flags = text_flags;
		p.want_x = Popup::CENTRED;
		p.want_y = Popup::CENTRED;
		p.unknown_1f88 = 0;
		p.x = 0;
		p.y = 0;
		p.width = 0;
		p.height = 0;
		p.unknown_1f9c = [0; 2];
		p.button_width = 0;
		p.button_height = 0;
		p.unknown_1fac = [0; 3];
		p.button_bottom = 0;
		p.button_gap = 0;
		p.unknown_1fc0 = 0;
		p.unknown_1fc4 = 0;
		p.unknown_1fc8 = [0; 2];
		p.flags = 0;
		p.unknown_1f84 = 0;
		p.unknown_1fd8 = 0;
		if !keep_look {
			reset_look(cx, id);
		}
		let parent = cx.ui.popup_parent;
		let setting = cx.ui.popup_defaults.button_setting_5fc.value;
		let owner = cx.ui.popup_owner;
		let owner_size = cx.ui.popup_owner_size;
		let p = popup(cx, id);
		p.default_parent = parent;
		p.button_setting_5fc = setting;
		p.owner = owner.window;
		p.owner_x = owner.x as i32;
		p.owner_y = owner.y as i32;
		p.owner_width = owner_size[0] as i32;
		p.owner_height = owner_size[1] as i32;
		if p.owner.is_some() {
			place_in_owner(cx, id);
		}
		let arena = popup(cx, id).choices_arena.0;
		cx.es.arenas[arena].reset();
	}

	/// The start of a popup's filling (Popup::clear_choices): the reset,
	/// then its flags (Popup's), the kind of its choices from flags 1, 2
	/// and 4, and its lists' and choices' arena of `bytes` (none, the heap,
	/// for 0, or with the flag 0x40000): 0, or 4 if the arena cannot have
	/// them. Every caller passes 0 bytes. Without the flag 0x100000 it is
	/// not shown in its owner.
	pub fn clear_choices(cx: &mut UiCx<'_>, id: WindowId, flags: u32, bytes: i32) -> u32 {
		Popup::reset_popup(cx, id);
		if flags & Popup::IN_OWNER == 0 {
			popup(cx, id).owner = None;
		}
		let choices = popup(cx, id).choices_id();
		let kind = if flags & 1 != 0 {
			PopupChoices::CHECK_KIND
		} else if flags & 2 != 0 {
			PopupChoices::LIST_KIND
		} else if flags & 4 != 0 {
			PopupChoices::TEXT_KIND
		} else {
			PopupChoices::RADIO_KIND
		};
		cx.ui.windows.part_mut::<PopupChoices>(choices).kind = kind;
		let arena = popup(cx, id).choices_arena.0;
		if bytes != 0 && cx.es.arenas[arena].resize(bytes as u32) != 0 {
			return 4;
		}
		if bytes != 0 && flags & 0x40000 == 0 {
			for texts in [true, false] {
				let p = popup(cx, id);
				let mut list = std::mem::take(if texts {
					&mut p.texts
				} else {
					&mut p.script_button_labels
				});
				list.clear_names(cx.es);
				list.list.index = 0;
				list.list.arena = Some(arena);
				let p = popup(cx, id);
				*(if texts {
					&mut p.texts
				} else {
					&mut p.script_button_labels
				}) = list;
			}
			PopupChoices::set_arena(cx, choices, Some(arena));
		} else {
			for texts in [true, false] {
				let p = popup(cx, id);
				let mut list = std::mem::take(if texts {
					&mut p.texts
				} else {
					&mut p.script_button_labels
				});
				clear_inline(cx, &mut list);
				list.list.arena = None;
				let p = popup(cx, id);
				*(if texts {
					&mut p.texts
				} else {
					&mut p.script_button_labels
				}) = list;
			}
			PopupChoices::set_allocation(cx, choices, 0);
		}
		popup(cx, id).flags = flags;
		if popup(cx, id).owner.is_none() {
			choices_part(cx, id).flags &= !OWNER_SIZE_FLAGS;
			Popup::set_position(cx, id, Popup::CENTRED, Popup::CENTRED);
		} else {
			place_in_owner(cx, id);
		}
		if flags & 0x1000 != 0 {
			Popup::set_position(cx, id, Popup::CENTRED, Popup::CENTRED);
		}
		let graphics = cx.es.window_graphics();
		cx.engine(|calls, ui| {
			region_map_reset(
				&mut ui.windows.part_mut::<Popup>(id).table,
				graphics,
				calls,
				10,
			)
		});
		crate::dispatch::begin_contents(cx, id);
		0
	}
}

/// close_popups(force): where it is a network game or `force`, the popups
/// that are shown and close for it (their flag 0x4000) reset: the popup
/// form, the main screen's popup, the notice popup and the popup that
/// runs; the tile's information box's form reset where it is shown; and the
/// network game's popup [guess] reset where shown, and forgotten.
pub fn close_popups(cx: &mut UiCx<'_>, force: bool) {
	if !is_multiplayer(cx.gs) && !force {
		return;
	}
	let close = |cx: &mut UiCx<'_>, id: WindowId| {
		if Window::shown(cx, id) != 0 && popup(cx, id).flags & Popup::NOT_NOW != 0 {
			Popup::reset_popup(cx, id);
		}
	};
	let form = cx.ui.popup_form.id;
	close(cx, form);
	// The main screen's popup (MainScreen::game_popup): its interface's
	// notice window.
	let gui = cx
		.ui
		.windows
		.part::<crate::main_screen::MainScreen>(cx.ui.main_screen.id)
		.main_gui
		.id;
	let screen_popup = cx
		.ui
		.windows
		.part::<crate::main_screen::MainGui>(gui)
		.notice_window
		.id;
	close(cx, screen_popup);
	let notice = cx.ui.notice_popup.id;
	close(cx, notice);
	if let Some(running) = cx.ui.popup_running {
		close(cx, running);
	}
	let tile_info = cx.ui.tile_info.id;
	if Window::shown(cx, tile_info) != 0 {
		Form::reset_form(cx, tile_info);
	}
	if let Some(mp) = cx.ui.mp_popup {
		if Window::shown(cx, mp) != 0 {
			Popup::reset_popup(cx, mp);
			cx.ui.mp_popup = None;
		}
	}
}
