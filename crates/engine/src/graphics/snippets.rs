//! The text parameters that a snippet's `$TEXT`, `$NUM` and `$LINK` take,
//! and their save and restore. Processing a snippet is the interface's
//! (its drop-downs read the choices of pickers and context menus).

use civ3_base::text::until_nul;

use crate::snippets::{SnippetPicker, snippet_state};
use crate::state::EngineState;

/// Where `text`'s first digit is, before its NUL, or none.
pub fn text_first_digit(text: &[u8]) -> Option<usize> {
	until_nul(text).iter().position(u8::is_ascii_digit)
}

/// A newline appended to `text`'s string: 0.
pub fn append_newline(text: &mut [u8]) -> u32 {
	let end = until_nul(text).len();
	text[end] = b'\n';
	text[end + 1] = 0;
	0
}

/// `$NUM<index>`'s value.
pub fn text_param_int(es: &mut EngineState, index: u32, value: i32) -> u32 {
	if index >= snippet_state::NUMBER_COUNT {
		return 3;
	}
	es.text_param_numbers[index as usize] = value;
	0
}

/// `$TEXT<index>`'s text, gender and plural, the defaults' for those below
/// 0.
pub fn text_param_string(
	es: &mut EngineState,
	index: u32,
	source: &[u8],
	gender: i32,
	plural: i32,
) -> u32 {
	if index >= snippet_state::TEXT_COUNT {
		return 3;
	}
	let i = index as usize;
	es.text_param_colors[i] = (if gender < 0 {
		es.text_param_default_gender
	} else {
		gender
	}) as u32;
	es.text_param_plurals[i] = (if plural < 0 {
		es.text_param_default_plural
	} else {
		plural
	}) as u32;
	let dest = &mut es.entered_text[i];
	dest[0] = 0;
	dest.assign(source);
	0
}

/// `$LINK<index>`'s text and target.
pub fn text_param_link(es: &mut EngineState, index: u32, source: &[u8], target: i32) -> u32 {
	if index >= snippet_state::TEXT_COUNT {
		return 3;
	}
	let link = &mut es.text_param_links[index as usize];
	link.text[0] = 0;
	link.text.assign(source);
	link.target = target;
	0
}

/// `$LIST<index>`'s picker and target.
pub fn text_param_list(
	es: &mut EngineState,
	index: u32,
	list: Option<SnippetPicker>,
	target: i32,
) -> u32 {
	if index >= snippet_state::TEXT_COUNT || list.is_none() {
		return 3;
	}
	let entry = &mut es.text_param_lists[index as usize];
	entry.picker = list;
	entry.target = target;
	0
}

/// The parameters saved: the default gender.
pub fn text_params_save(es: &mut EngineState) -> i32 {
	let gender = es.text_param_default_gender;
	es.text_param_saved_gender = gender;
	*es.text_param_saved_strings = *es.entered_text;
	es.text_param_saved_plural = es.text_param_default_plural;
	es.text_param_saved_genders = es.text_param_colors;
	es.text_param_saved_numbers = es.text_param_numbers;
	es.text_param_saved_plurals = es.text_param_plurals;
	es.text_param_saved_choices = es.text_param_choices;
	es.text_param_saved_links = es.text_param_links;
	gender
}

/// The parameters saved restored: the default gender.
pub fn text_params_restore(es: &mut EngineState) -> i32 {
	let gender = es.text_param_saved_gender;
	*es.entered_text = *es.text_param_saved_strings;
	es.text_param_default_plural = es.text_param_saved_plural;
	es.text_param_default_gender = gender;
	es.text_param_colors = es.text_param_saved_genders;
	es.text_param_numbers = es.text_param_saved_numbers;
	es.text_param_plurals = es.text_param_saved_plurals;
	es.text_param_choices = es.text_param_saved_choices;
	es.text_param_links = es.text_param_saved_links;
	gender
}

#[cfg(test)]
mod tests {
	use super::*;

	#[test]
	fn digits_and_newlines() {
		assert_eq!(text_first_digit(b"ab3c"), Some(2));
		assert_eq!(text_first_digit(b"ab\x003"), None);
		let mut text = *b"ab\0xx";
		assert_eq!(append_newline(&mut text), 0);
		assert_eq!(&text, b"ab\n\0x");
	}

	#[test]
	fn parameters_save_and_restore() {
		let mut es = Box::new(EngineState::new());
		es.text_param_default_gender = 1;
		assert_eq!(text_param_string(&mut es, 2, b"Rome", -1, 3), 0);
		assert_eq!(text_param_string(&mut es, 10, b"x", 0, 0), 3);
		assert_eq!(text_param_int(&mut es, 19, -5), 0);
		assert_eq!(text_param_int(&mut es, 20, 1), 3);
		assert_eq!(text_param_link(&mut es, 0, b"Link", 7), 0);
		assert_eq!(text_param_list(&mut es, 0, None, 1), 3);
		assert_eq!(
			(
				es.entered_text[2].view(),
				es.text_param_colors[2],
				es.text_param_plurals[2]
			),
			(&b"Rome"[..], 1, 3)
		);
		assert_eq!(text_params_save(&mut es), 1);
		text_param_string(&mut es, 2, b"Paris", 0, 0);
		es.text_param_default_gender = 2;
		es.text_param_numbers[19] = 0;
		assert_eq!(text_params_restore(&mut es), 1);
		assert_eq!(es.entered_text[2].view(), b"Rome");
		assert_eq!(
			(es.text_param_numbers[19], es.text_param_default_gender),
			(-5, 1)
		);
		assert_eq!(es.text_param_links[0].text.view(), b"Link");
	}
}
