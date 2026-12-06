//! The popup's script reader, its slot 0x170, which fills a popup from a
//! section of the script (Text\script.txt): its lines of text, its choices
//! or a text field's lines, and the '#' words that set its look, its
//! choices' kind, its sounds, its picture and its buttons' texts.

use civ3_base::FixedString;
use civ3_base::crt::strings::{is_digit, read_decimal};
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
const none: i32 = -1;
const xs: i32 = 0;
const ys: i32 = 1;
const x: i32 = 2;
const y: i32 = 3;
const col: i32 = 4;
const caption: i32 = 5;
const checkbox: i32 = 6;
const editbox: i32 = 7;
const listbox: i32 = 8;
const active: i32 = 9;
const text_word: i32 = 10;
const itemlist: i32 = 11;
const itemindex: i32 = 12;
const button: i32 = 13;
const extra: i32 = 14;
const wave: i32 = 15;
const vol: i32 = 16;
const pitch: i32 = 17;
const fade: i32 = 18;
const pan: i32 = 19;
const sprite: i32 = 20;
const comment: i32 = 21;
const ok_text: i32 = 22;
const cancel_text: i32 = 23;

const template_kept: u32 = 0x80;
const field_size: usize = 0x1000;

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
		let kept = flags & template_kept != 0;
		if !kept {
			Popup::reset_popup(cx, id);
		}
		let kind = if flags & 1 != 0 {
			PopupChoices::check_kind
		} else if flags & 2 != 0 {
			PopupChoices::list_kind
		} else if flags & 4 != 0 {
			PopupChoices::text_kind
		} else {
			PopupChoices::radio_kind
		};
		cx.ui.windows.part_mut::<PopupChoices>(choices).kind = kind;
		if !kept {
			let error = Popup::clear_choices(cx, id, flags, 0);
			if error != 0 {
				return error;
			}
		}
		if flags & Popup::in_owner == 0 {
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
			let mut line = FixedString::<field_size>::new();
			process_text_snippet(cx, &read, line.data_mut());
			if line.data()[0] != b'#' {
				let expanded = line.view().to_vec();
				// A line of the text, of a text field, or a choice (of the
				// id itemindex gave, or the next row's).
				if in_text {
					Popup::add_text(cx, id, Some(&expanded), false);
				} else if popup(cx, id).flags & PopupChoices::text_kind != 0 {
					let count = PopupChoices::choice_count(cx, choices);
					let buffer = if count as i32 >= TextFieldGroupState::count as i32 {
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
				none => {
					if argument.first() == Some(&b'#') {
						continue;
					}
					if crate::dispatch::read_directive(cx, id, &argument) & 0xff == 0 {
						text_close(cx.es);
						return 0;
					}
				}
				xs => {
					if popup(cx, id).owner.is_none() {
						Popup::set_choice_height(cx, id, number(&argument));
					}
				}
				ys => {
					if popup(cx, id).owner.is_none() {
						Popup::set_choice_spacing(cx, id, number(&argument));
					}
				}
				x => {
					Popup::set_position(cx, id, number(&argument), Popup::keep);
				}
				y => {
					Popup::set_position(cx, id, Popup::keep, number(&argument));
				}
				col => {
					cx.ui.windows.part_mut::<ListBoxBase>(choices).column_count = number(&argument);
				}
				caption => {
					Popup::set_title(cx, id, Some(&argument));
				}
				checkbox | listbox => {
					let kind = if word == checkbox {
						PopupChoices::check_kind
					} else {
						PopupChoices::list_kind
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
				editbox => {
					popup(cx, id).flags |= 4;
					cx.ui.windows.part_mut::<PopupChoices>(choices).kind = PopupChoices::text_kind;
				}
				active => popup(cx, id).preset = number(&argument),
				text_word => in_text = true,
				itemlist => in_text = false,
				itemindex => {
					numbered = true;
					next_id = number(&argument);
				}
				button => {
					Popup::add_script_button(cx, id, Some(&argument));
				}
				extra => popup(cx, id).unknown_1f84 = number(&argument) as u32,
				wave => {
					let (hidden, at) = sound(cx, &argument);
					// The C runtime's isdigit of the (signed) character.
					if is_digit(at.first().copied().unwrap_or(0) as i8) {
						record(cx, id, hidden).number = number(&at);
					} else {
						let to = record(cx, id, hidden);
						to.file.data_mut()[0] = 0;
						to.file.assign(&at);
					}
				}
				vol => {
					let (hidden, at) = sound(cx, &argument);
					record(cx, id, hidden).volume = number(&at);
				}
				pitch => {
					let (hidden, at) = sound(cx, &argument);
					record(cx, id, hidden).pitch = number(&at);
				}
				fade => {
					let (hidden, at) = sound(cx, &argument);
					record(cx, id, hidden).fade = number(&at);
				}
				pan => {
					let (hidden, at) = sound(cx, &argument);
					record(cx, id, hidden).pan = number(&at);
				}
				sprite => {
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
				comment => {}
				ok_text => {
					Popup::set_ok_button_text(cx, id, Some(&argument));
					Popup::set_ok_tooltip(cx, id, Some(&argument));
				}
				cancel_text => {
					Popup::set_cancel_button_text(cx, id, Some(&argument));
					Popup::set_cancel_tooltip(cx, id, Some(&argument));
				}
				_ => {}
			}
		}
	}
}
