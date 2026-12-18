//! The popup's reset and the start of its filling: every popup the game
//! shows is reset to its defaults (those of the image and of the
//! start-up's setters) and its lists emptied, then told what kind of
//! choices it has and in which arena they are made. The original inlines
//! the name lists' clears.

use civ3_engine::regions::WindowId;
use civ3_engine::ui::map::regions::spot_init;
use civ3_engine::ui::name_list::NameList;
use civ3_game::net::multiplayer::is_multiplayer;

use crate::check_box::CheckBoxState;
use crate::choice_grid::SpriteBoxState;
use crate::edit_group::EditGroupState;
use crate::engine::form::{GraphicWindow, Window};
use crate::list_box::{ListBox, ListBoxBase};
use crate::popup::popup_setters::{choices_part, popup};
use crate::popup::{BasePopup, Dialogs, PopupSound};
use crate::radio_list::RadioButtonState;
use crate::state::UiCx;

const OWNER_SIZE_FLAGS: u32 = ListBoxBase::FIXED_HEIGHT | ListBoxBase::FIXED_WIDTH;

/// The popup shown in its owner: its choices' height and spacing and its
/// place the owner's, its choices' flags 1 and 2 set.
fn place_in_owner(cx: &mut UiCx<'_>, id: WindowId) {
	let popup_data = popup(cx, id);
	let (w, h, x, y) = (
		popup_data.owner_width,
		popup_data.owner_height,
		popup_data.owner_x,
		popup_data.owner_y,
	);
	BasePopup::set_choice_height(cx, id, w);
	BasePopup::set_choice_spacing(cx, id, h);
	BasePopup::set_position(cx, id, x, y);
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
	let button_border_color = cx.ui.popup_button_border_color;
	let button_focus_box_color = cx.ui.popup_button_focus_box_color;
	let popup_backgrounds = cx.ui.popup_backgrounds;
	let popup_data = popup(cx, id);
	// Reset takes both scale terms from the numerator, unlike construction.
	popup_data.sprite_scale_num = defaults.sprite_scale_num;
	popup_data.sprite_scale_den = defaults.sprite_scale_num;
	popup_data.background_color = defaults.background_color;
	for k in 0..4 {
		popup_data.fonts[k] = fonts[k];
		popup_data.text_colors[k] = defaults.text_colors[k];
		popup_data.shadow_colors[k] = defaults.text_shadow_colors[k];
		popup_data.shadow_dx[k] = defaults.text_shadow_dx[k];
		popup_data.shadow_dy[k] = defaults.text_shadow_dy[k];
	}
	popup_data.grid_handlers = [None; 3];
	for k in 0..3 {
		popup_data.button_fonts[k] = button_fonts[k];
		popup_data.button_text_colors[k] = defaults.button_text_colors[k].value;
		popup_data.button_shadow_colors[k] = defaults.button_shadow_colors[k];
		popup_data.button_shadow_dx[k] = defaults.button_shadow_dx[k];
		popup_data.button_shadow_dy[k] = defaults.button_shadow_dy[k];
	}
	popup_data.button_upper_bevel_color = defaults.button_upper_bevel_color;
	popup_data.button_lower_bevel_color = defaults.button_lower_bevel_color;
	popup_data.button_bevel_thickness = defaults.button_bevel_thickness;
	popup_data.button_border_color = button_border_color;
	popup_data.button_focus_box_color = button_focus_box_color;

	for k in (0..3).rev() {
		popup_data.backgrounds[k] = popup_backgrounds[k];
	}
}

impl BasePopup {
	/// The reset, which the popups' destructors and popup_begin call: its
	/// own texts freed, its members and lists emptied, its buttons and place
	/// reset and its look and owner the defaults'. A popup whose byte 0x574
	/// is set keeps its sprite and its look.
	pub fn reset_popup(cx: &mut UiCx<'_>, id: WindowId) {
		crate::dispatch::on_close(cx, id);
		let style = cx.ui.popup_window_style;
		let hook = cx.gs.popup_choices_hook;
		let shown = PopupSound::from_bytes(&cx.gs.popup_choices_shown.0);
		let hidden = PopupSound::from_bytes(&cx.ui.popup_choices_hidden);
		let art = cx.ui.popup_button_art;
		let images = cx.ui.popup_button_images;
		let popup_data = popup(cx, id);
		popup_data.style = style;
		popup_data.choices_hook = hook;
		popup_data.choices_shown = shown;
		popup_data.choices_hidden = hidden;
		popup_data.ok_text = None;
		popup_data.cancel_text = None;
		popup_data.ok_tooltip = None;
		popup_data.cancel_tooltip = None;
		popup_data.frame = Some(id);
		popup_data.button_art.state_fills = art.state_fills;
		popup_data.button_art.piece_sprites = art.piece_sprites;
		popup_data.ok_pictures = images[0];
		popup_data.cancel_pictures = images[1];
		let choices = popup_data.choices_id();
		ListBox::close(cx, choices);
		CheckBoxState::close(cx, choices);
		RadioButtonState::reset_list(cx, choices);
		SpriteBoxState::reset_control(cx, choices);
		EditGroupState::close(cx, choices);
		GraphicWindow::close(cx, id);
		popup(cx, id).script_button_count = 0;
		let keep_look = popup(cx, id).keep_look != 0;
		if !keep_look {
			let picture = popup(cx, id).picture_sprite.0;
			let mut lent = std::mem::take(&mut cx.es.sprites[picture]);
			lent.close(cx.es);
			cx.es.sprites[picture] = lent;
			let popup_data = popup(cx, id);
			popup_data.picture = None;
			popup_data.inline_picture = None;
		}
		let popup_data = popup(cx, id);
		popup_data.result = 0;
		popup_data.preset = -1;
		popup_data.title = None;
		popup_data.content_indent = 0;
		popup_data.text_style = -1;
		let (ok, cancel) = (popup_data.ok_button.id, popup_data.cancel_button.id);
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
				crate::dispatch::delete_instance(cx, button, true);
				popup(cx, id).choice_buttons[k] = None;
			}
		}
		let margins = cx.ui.popup_edge_padding;
		let margin_padding = cx.ui.popup_margin_padding;
		let object_padding = cx.ui.popup_object_padding;
		let popup_data = popup(cx, id);
		// The last two the other way round, as in the constructor.
		for k in 0..4 {
			popup_data.edge_padding[k] = margins[if k < 2 { k } else { 5 - k }];
		}
		popup_data.margin_padding = margin_padding;
		popup_data.object_padding = object_padding;
		popup_data.want_x = BasePopup::CENTRED;
		popup_data.want_y = BasePopup::CENTRED;
		popup_data.button_count = 0;
		popup_data.x = 0;
		popup_data.y = 0;
		popup_data.width = 0;
		popup_data.height = 0;
		popup_data.choices_height = 0;
		popup_data.reserved_choice_metric = 0;
		popup_data.button_width = 0;
		popup_data.button_height = 0;
		popup_data.text_height = 0;
		popup_data.picture_space = 0;
		popup_data.picture_height = 0;
		popup_data.scaled_margin_padding = 0;
		popup_data.scaled_object_padding = 0;
		popup_data.margin_top = 0;
		popup_data.margin_bottom = 0;
		popup_data.margin_left = 0;
		popup_data.margin_right = 0;
		popup_data.flags = 0;
		popup_data.script_extra = 0;
		popup_data.answer_button = 0;
		if !keep_look {
			reset_look(cx, id);
		}
		let parent = cx.ui.popup_parent;
		let setting = cx.ui.popup_defaults.button_back_color.value;
		let owner = cx.ui.popup_owner;
		let owner_size = cx.ui.popup_owner_size;
		let popup_data = popup(cx, id);
		popup_data.default_parent = parent;
		popup_data.button_back_color = setting;
		popup_data.owner = owner.window;
		popup_data.owner_x = owner.x as i32;
		popup_data.owner_y = owner.y as i32;
		popup_data.owner_width = owner_size[0] as i32;
		popup_data.owner_height = owner_size[1] as i32;
		if popup_data.owner.is_some() {
			place_in_owner(cx, id);
		}
		let arena = popup(cx, id).choices_arena.0;
		cx.es.arenas[arena].reset();
	}

	/// The start of a popup's filling (BasePopup::clear_choices): the reset,
	/// then its flags (Popup's), the kind of its choices from flags 1, 2
	/// and 4, and its lists' and choices' arena of `bytes` (none, the heap,
	/// for 0, or with the flag 0x40000). Every caller passes 0 bytes. Without the flag 0x100000 it is
	/// not shown in its owner.
	pub fn clear_choices(cx: &mut UiCx<'_>, id: WindowId, flags: u32, bytes: i32) -> u32 {
		BasePopup::reset_popup(cx, id);
		if flags & BasePopup::IN_OWNER == 0 {
			popup(cx, id).owner = None;
		}
		let choices = popup(cx, id).choices_id();
		let kind = if flags & 1 != 0 {
			Dialogs::CHECK_KIND
		} else if flags & 2 != 0 {
			Dialogs::LIST_KIND
		} else if flags & 4 != 0 {
			Dialogs::TEXT_KIND
		} else {
			Dialogs::RADIO_KIND
		};
		cx.ui.windows.part_mut::<Dialogs>(choices).kind = kind;
		let arena = popup(cx, id).choices_arena.0;
		if bytes != 0 {
			cx.es.arenas[arena].resize(bytes as u32);
		}
		if bytes != 0 && flags & 0x40000 == 0 {
			for texts in [true, false] {
				let popup_data = popup(cx, id);
				let mut list = std::mem::take(if texts {
					&mut popup_data.texts
				} else {
					&mut popup_data.script_button_labels
				});
				list.clear_names(cx.es);
				list.list.index = 0;
				list.list.arena = Some(arena);
				let popup_data = popup(cx, id);
				*(if texts {
					&mut popup_data.texts
				} else {
					&mut popup_data.script_button_labels
				}) = list;
			}
			Dialogs::set_arena(cx, choices, Some(arena));
		} else {
			for texts in [true, false] {
				let popup_data = popup(cx, id);
				let mut list = std::mem::take(if texts {
					&mut popup_data.texts
				} else {
					&mut popup_data.script_button_labels
				});
				clear_inline(cx, &mut list);
				list.list.arena = None;
				let popup_data = popup(cx, id);
				*(if texts {
					&mut popup_data.texts
				} else {
					&mut popup_data.script_button_labels
				}) = list;
			}
			Dialogs::set_allocation(cx, choices, 0);
		}
		popup(cx, id).flags = flags;
		if popup(cx, id).owner.is_none() {
			choices_part(cx, id).flags &= !OWNER_SIZE_FLAGS;
			BasePopup::set_position(cx, id, BasePopup::CENTRED, BasePopup::CENTRED);
		} else {
			place_in_owner(cx, id);
		}
		if flags & 0x1000 != 0 {
			BasePopup::set_position(cx, id, BasePopup::CENTRED, BasePopup::CENTRED);
		}
		let graphics = cx.es.window_graphics();
		cx.engine(|calls, ui| {
			spot_init(
				&mut ui.windows.part_mut::<BasePopup>(id).table,
				graphics,
				calls,
				10,
			)
		});
		crate::dispatch::on_init(cx, id);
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
		if Window::shown(cx, id) != 0 && popup(cx, id).flags & BasePopup::NONBLOCKING != 0 {
			BasePopup::reset_popup(cx, id);
		}
	};
	let form = cx.ui.popup_form.id;
	close(cx, form);
	// The main screen's popup (Console::game_popup): its interface's
	// notice window.
	let gui = cx
		.ui
		.windows
		.part::<crate::main_screen::Console>(cx.ui.console.id)
		.game_interface
		.id;
	let screen_popup = cx
		.ui
		.windows
		.part::<crate::main_screen::GameInterface>(gui)
		.notice_window
		.id;
	close(cx, screen_popup);
	let notice = cx.ui.advisor_message_popup.id;
	close(cx, notice);
	if let Some(running) = cx.ui.popup_running {
		close(cx, running);
	}
	let tile_info = cx.ui.tile_info.id;
	if Window::shown(cx, tile_info) != 0 {
		GraphicWindow::close(cx, tile_info);
	}
	if let Some(mp) = cx.ui.mp_popup
		&& Window::shown(cx, mp) != 0
	{
		BasePopup::reset_popup(cx, mp);
		cx.ui.mp_popup = None;
	}
}
