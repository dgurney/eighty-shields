//! The popup's script reader, its slot 0x170, which fills a popup from a
//! section of the script (Text\script.txt): its lines of text, its choices
//! or a text field's lines, and the '#' words that set its look, its
//! choices' kind, its sounds, its picture and its buttons' texts.

use civ3_base::FixedString;
use civ3_base::crt::strings::read_decimal;
use civ3_base::text::cstr;
use civ3_engine::files::{string_trim, text_open, text_read_line};
use civ3_engine::graphics::image_size::pcx_image_size;
use civ3_engine::regions::WindowId;
use civ3_engine::text::text_fields::script_keyword;
use civ3_engine::text::text_fields::text_close;

use crate::engine::graphics::snippets::process_text_snippet;
use crate::list_box::ListBoxBase;
use crate::popup::popup_setters::popup;
use crate::popup::{Popup, PopupChoices};
use crate::state::UiCx;
use crate::text_field_group::TextFieldGroupState;

// The script's words (script_keywords, as script_keyword numbers them).
const NONE: i32 = -1;
const XS: i32 = 0;
const YS: i32 = 1;
const X: i32 = 2;
const Y: i32 = 3;
const COL: i32 = 4;
const CAPTION: i32 = 5;
const CHECKBOX: i32 = 6;
const EDITBOX: i32 = 7;
const LISTBOX: i32 = 8;
const ACTIVE: i32 = 9;
const TEXT_WORD: i32 = 10;
const ITEMLIST: i32 = 11;
const ITEMINDEX: i32 = 12;
const BUTTON: i32 = 13;
const EXTRA: i32 = 14;
const WAVE: i32 = 15;
const VOL: i32 = 16;
const PITCH: i32 = 17;
const FADE: i32 = 18;
const PAN: i32 = 19;
const SPRITE: i32 = 20;
const COMMENT: i32 = 21;
const OK_TEXT: i32 = 22;
const CANCEL_TEXT: i32 = 23;

const TEMPLATE_KEPT: u32 = 0x80;
const FIELD_SIZE: usize = 0x1000;

impl Popup {
	/// (0x00610df0) The popup's slot 0x170: its text, choices, look and
	/// sounds from a section of a script (Text\script.txt), after a reset
	/// and the start of its filling unless the flags have 0x80. 0 at the
	/// section's end (a directive's), 1 if the section is not found or the
	/// file ends, 3 without a section, or the start's error. The window
	/// system's slot passes its texts as they are, so an empty path is the
	/// game's script and an empty key none, as a null one is the original's.
	#[allow(clippy::too_many_arguments)]
	pub fn load_script(
		cx: &mut UiCx<'_>,
		id: WindowId,
		path: Option<&[u8]>,
		key: Option<&[u8]>,
		choice: i32,
		text: Option<&[u8]>,
		flags: u32,
		owner_frame: Option<WindowId>,
	) -> u32 {
		let path = path.filter(|p| !cstr::view(p).is_empty());
		let key = key.filter(|k| !cstr::view(k).is_empty());
		let choices = popup(cx, id).choices_id();
		{
			let p = popup(cx, id);
			p.script_path = path.map(<[u8]>::to_vec);
			p.script_key = key.map(<[u8]>::to_vec);
			p.script_choice = choice;
			p.script_text = text.map(<[u8]>::to_vec);
			p.script_flags = flags;
			p.script_frame = owner_frame;
		}
		let mut in_text = true;
		let mut numbered = false;
		let mut next_id = 0;
		let kept = flags & TEMPLATE_KEPT != 0;
		if !kept {
			Popup::reset_popup(cx, id);
		}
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
		if !kept {
			let error = Popup::clear_choices(cx, id, flags, 0);
			if error != 0 {
				return error;
			}
		}
		if flags & Popup::IN_OWNER == 0 {
			popup(cx, id).owner = None;
		}
		if let Some(frame) = owner_frame {
			crate::engine::form::Window::shown(cx, frame);
			popup(cx, id).frame = Some(frame);
		}
		popup(cx, id).preset = choice;
		let Some(key) = key else {
			return 3;
		};
		if let Some(text) = text {
			TextFieldGroupState::set_label(cx, choices, Some(text), 0);
		}
		let path = match path {
			Some(path) => path.to_vec(),
			None => cx.ui.script_path.view().to_vec(),
		};
		if text_open(cx.es, Some(&path), Some(key)) {
			return 1;
		}

		loop {
			let Some(read) = text_read_line(cx.es).map(<[u8]>::to_vec) else {
				return 1;
			};
			if read.first().is_none_or(|&b| b == 0) {
				in_text = false;
				continue;
			}
			// The original's snippet buffer.
			let mut line = FixedString::<FIELD_SIZE>::new();
			process_text_snippet(cx, &read, line.data_mut());
			if line.data()[0] != b'#' {
				let expanded = line.view().to_vec();
				// A line of the text, of a text field, or a choice (of the
				// id itemindex gave, or the next row's).
				if in_text {
					Popup::add_text(cx, id, Some(&expanded), false);
				} else if popup(cx, id).flags & PopupChoices::TEXT_KIND != 0 {
					let count = PopupChoices::choice_count(cx, choices);
					let buffer = if count as i32 >= TextFieldGroupState::COUNT as i32 {
						None
					} else if text.is_some() && count == 0 {
						text.map(<[u8]>::to_vec)
					} else {
						Some(cx.es.entered_text[count as usize].view().to_vec())
					};
					TextFieldGroupState::add(
						cx,
						choices,
						Some(&expanded),
						buffer.as_deref(),
						choice as u32,
					);
				} else if numbered {
					PopupChoices::add_choice(cx, choices, Some(&expanded), next_id);
					numbered = false;
				} else {
					let rows = cx.ui.windows.part::<ListBoxBase>(choices).rows.list.count;
					PopupChoices::add_choice(cx, choices, Some(&expanded), rows);
				}
				continue;
			}

			let mut cursor = 1usize;
			let word = script_keyword(cx.es, line.data_mut(), &mut cursor);
			let argument = cstr::view(&line.data()[cursor..]).to_vec();
			let number = |at: &[u8]| read_decimal(at);
			// A leading 2 selects the hidden transition's record.
			let sound = |cx: &mut UiCx<'_>, argument: &[u8]| -> (bool, Vec<u8>) {
				if argument.first() != Some(&b'2') {
					return (false, argument.to_vec());
				}
				// The rest trimmed in place, moved to its start.
				let mut at = argument[1..].to_vec();
				at.push(0);
				string_trim(&mut at);
				let _ = cx;
				(true, cstr::view(&at).to_vec())
			};
			fn record<'a>(
				cx: &'a mut UiCx<'_>,
				id: WindowId,
				hidden: bool,
			) -> &'a mut crate::popup::PopupSound {
				let p = popup(cx, id);
				if hidden {
					&mut p.choices_hidden
				} else {
					&mut p.choices_shown
				}
			}
			match word {
				NONE => {
					if argument.first() == Some(&b'#') {
						continue;
					}
					if crate::dispatch::read_directive(cx, id, &argument) & 0xff == 0 {
						text_close(cx.es);
						return 0;
					}
				}
				XS => {
					if popup(cx, id).owner.is_none() {
						Popup::set_choice_height(cx, id, number(&argument));
					}
				}
				YS => {
					if popup(cx, id).owner.is_none() {
						Popup::set_choice_spacing(cx, id, number(&argument));
					}
				}
				X => {
					Popup::set_position(cx, id, number(&argument), Popup::KEEP);
				}
				Y => {
					Popup::set_position(cx, id, Popup::KEEP, number(&argument));
				}
				COL => {
					cx.ui.windows.part_mut::<ListBoxBase>(choices).column_count = number(&argument);
				}
				CAPTION => {
					Popup::set_title(cx, id, Some(&argument));
				}
				CHECKBOX | LISTBOX => {
					let kind = if word == CHECKBOX {
						PopupChoices::CHECK_KIND
					} else {
						PopupChoices::LIST_KIND
					};
					popup(cx, id).flags |= kind;
					cx.ui.windows.part_mut::<PopupChoices>(choices).kind = kind;
					let rows = number(&argument);
					if rows != 0 {
						cx.ui
							.windows
							.part_mut::<ListBoxBase>(choices)
							.most_column_rows = rows;
					}
				}
				EDITBOX => {
					popup(cx, id).flags |= 4;
					cx.ui.windows.part_mut::<PopupChoices>(choices).kind = PopupChoices::TEXT_KIND;
				}
				ACTIVE => popup(cx, id).preset = number(&argument),
				TEXT_WORD => in_text = true,
				ITEMLIST => in_text = false,
				ITEMINDEX => {
					numbered = true;
					next_id = number(&argument);
				}
				BUTTON => {
					Popup::add_script_button(cx, id, Some(&argument));
				}
				EXTRA => popup(cx, id).unknown_1f84 = number(&argument) as u32,
				WAVE => {
					let (hidden, at) = sound(cx, &argument);
					if at.first().is_some_and(u8::is_ascii_digit) {
						record(cx, id, hidden).number = number(&at);
					} else {
						let to = record(cx, id, hidden);
						to.file.data_mut()[0] = 0;
						to.file.assign(&at);
					}
				}
				VOL => {
					let (hidden, at) = sound(cx, &argument);
					record(cx, id, hidden).volume = number(&at);
				}
				PITCH => {
					let (hidden, at) = sound(cx, &argument);
					record(cx, id, hidden).pitch = number(&at);
				}
				FADE => {
					let (hidden, at) = sound(cx, &argument);
					record(cx, id, hidden).fade = number(&at);
				}
				PAN => {
					let (hidden, at) = sound(cx, &argument);
					record(cx, id, hidden).pan = number(&at);
				}
				SPRITE => {
					let mut width = 0u32;
					let mut height = 0u32;
					if pcx_image_size(cx.es, &argument, &mut width, &mut height) != 0 {
						continue;
					}
					let picture = popup(cx, id).picture_sprite.0;
					let mut lent = std::mem::take(&mut cx.es.sprites[picture]);
					let failed = lent.defer_file(cx.es, &argument, width, height);
					cx.es.sprites[picture] = lent;
					if failed == 0 {
						popup(cx, id).unknown_13d8 = Some(picture);
					}
				}
				COMMENT => {}
				OK_TEXT => {
					Popup::set_ok_button_text(cx, id, Some(&argument));
					Popup::set_ok_tooltip(cx, id, Some(&argument));
				}
				CANCEL_TEXT => {
					Popup::set_cancel_button_text(cx, id, Some(&argument));
					Popup::set_cancel_tooltip(cx, id, Some(&argument));
				}
				_ => {}
			}
		}
	}
}
