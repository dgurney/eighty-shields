//! The interface's part of the text snippets: a text's snippets expanded,
//! its drop-downs given the choices of their pickers or context menus; the
//! rules' dates reach it through `Interface::process_text_snippet`.

use civ3_base::text::until_nul;
use civ3_engine::snippets::snippet_state;
use civ3_engine::state::EngineState;

use crate::context_menu::PullDown;
use crate::controls::picker::combo_item_string;
use crate::state::UiCx;

const TEXT_SIZE: usize = snippet_state::TEXT_SIZE as usize;
/// The end of the text parameters' strings, laid end to end as the
/// original's `entered_text` (0x00cb8b38) lays them out.
const TEXTS_END: usize = TEXT_SIZE * snippet_state::TEXT_COUNT as usize;

/// Where a selector's choice is read: the input, or the text parameters'
/// strings, at an offset from the first one's start.
#[derive(Clone, Copy, PartialEq, Eq)]
enum Source {
	Input,
	Parameters,
}

/// The output and where its next byte goes. A byte past the buffer's end is
/// dropped, where the original writes on past it.
struct Output<'a> {
	buffer: &'a mut [u8],
	at: usize,
}

impl Output<'_> {
	fn put(&mut self, at: usize, byte: u8) {
		if let Some(slot) = self.buffer.get_mut(at) {
			*slot = byte;
		}
	}

	fn push(&mut self, byte: u8) {
		self.put(self.at, byte);
		self.at += 1;
	}

	fn terminate(&mut self) {
		self.put(self.at, 0);
	}

	/// strlen of the output from where its next byte goes, to the buffer's
	/// end where it has no NUL.
	fn length(&self) -> usize {
		self.buffer.get(self.at..).map_or(0, |s| until_nul(s).len())
	}

	/// strcat at the output: after the string there, which before the first
	/// command is what the buffer held.
	fn append(&mut self, text: &[u8]) {
		let mut at = self.at + self.length();
		for &byte in until_nul(text) {
			self.put(at, byte);
			at += 1;
		}
		self.put(at, 0);
	}

	/// The next byte's place moved past what the appends wrote.
	fn finish_append(&mut self) {
		self.at += self.length();
	}
}

/// Where `needle` is in `text`'s string from `from`, as an offset in `text`.
fn find(text: &[u8], from: usize, needle: &[u8]) -> Option<usize> {
	until_nul(&text[from..])
		.windows(needle.len())
		.position(|w| w == needle)
		.map(|k| from + k)
}

/// The first digit of `text`'s string from `from`.
fn first_digit(text: &[u8], from: usize) -> Option<usize> {
	until_nul(&text[from..])
		.iter()
		.position(u8::is_ascii_digit)
		.map(|k| from + k)
}

/// A selector's or a command's digit: its byte, signed as the original's
/// `char`, less '0'.
fn digit_value(byte: u8) -> i32 {
	i32::from(byte as i8) - i32::from(b'0')
}

/// The byte at `at` of the text parameters' strings, which a read runs on
/// across, as the original's does; 0 past their end.
fn parameter_byte(es: &EngineState, at: usize) -> u8 {
	es.entered_text
		.get(at / TEXT_SIZE)
		.map_or(0, |text| text.data()[at % TEXT_SIZE])
}

/// The text parameters' string at `at`, to its NUL.
fn parameter_string(es: &EngineState, mut at: usize) -> Vec<u8> {
	let mut text = Vec::new();
	loop {
		let byte = parameter_byte(es, at);
		if byte == 0 {
			return text;
		}
		text.push(byte);
		at += 1;
	}
}

/// The French articles before a vowel or an 'h' elided ("de " to "d'").
fn elide_french_articles(text: &mut [u8]) {
	const ARTICLES: [&[u8]; 6] = [b" de ", b" le ", b" la ", b"De ", b"Le ", b"La "];
	let mut from = 0;
	loop {
		let mut earliest: Option<usize> = None;
		let mut ending = 0;
		for (i, article) in ARTICLES.iter().enumerate() {
			let Some(at) = find(text, from, article) else {
				continue;
			};
			if earliest.is_none_or(|e| at < e) {
				earliest = Some(at);
				ending = at + if i < 3 { 2 } else { 1 };
			}
		}
		let Some(earliest) = earliest else {
			return;
		};
		let byte = |text: &[u8], at: usize| text.get(at).copied().unwrap_or(0);
		let next = byte(text, ending + 2);
		if next != 0 && b"aeiouyhAEIOUYH".contains(&next) {
			text[ending] = b'\'';
			let mut offset = 1;
			loop {
				let ch = byte(text, ending + offset + 1);
				if let Some(slot) = text.get_mut(ending + offset) {
					*slot = ch;
				}
				if ch == 0 {
					break;
				}
				offset += 1;
			}
		}
		from = earliest + 1;
	}
}

/// The text of the choice of the drop-down of text parameter `index`: its
/// picker's chosen row's, or where it has no picker, its context menu's
/// item's. None where neither gives a text, where the original's string
/// copy faults through null.
fn dropdown_choice(cx: &mut UiCx<'_>, index: usize) -> Option<Vec<u8>> {
	if let Some(picker) = cx.es.text_param_lists[index].picker {
		let chosen = cx.ui.windows.pickers[picker].picker.selected_id;
		return combo_item_string(cx, picker, chosen);
	}
	let choice = cx.es.text_param_choices[index];
	let menu = choice.menu?.cast();
	let row = PullDown::id_to_index(cx, menu, choice.id);
	if row >= PullDown::CAPACITY {
		return None;
	}
	let items = &cx.ui.windows.part::<PullDown>(menu).items;
	usize::try_from(row)
		.ok()
		.and_then(|row| items.get(row))
		.and_then(|item| item.text.clone())
}

/// (0x0061bca0) `input`'s snippets processed into `output`: 0, or 14 for a
/// command whose digit names no parameter or that has no digit, the output
/// then as far as it was written.
pub fn process_text_snippet(cx: &mut UiCx<'_>, input: &[u8], output: &mut [u8]) -> u32 {
	// The input's string; a selector's skip alone reads on past its NUL.
	let text = until_nul(input);
	let read_input = |at: usize| input.get(at).copied().unwrap_or(0);
	let mut out = Output {
		buffer: output,
		at: 0,
	};
	let mut from = 0;
	// A numeric plural selector does not set gender; treat an unset first
	// gender-dependent selection as masculine.
	let mut gender: u32 = 0;
	let prefix = |out: &mut Output<'_>, from: usize, end: usize| {
		for &byte in &text[from..end] {
			out.push(byte);
		}
		out.terminate();
	};
	while let Some(token) = find(text, from, b"$") {
		let rest = &text[token..];
		let at = |k: usize| text.get(token + k).copied().unwrap_or(0);
		let kind = at(1);
		if kind == b'$' || (kind == b'L' && rest.starts_with(b"$LINK<")) {
			prefix(&mut out, from, token + 1);
			from = token + if kind == b'$' { 2 } else { 1 };
			continue;
		}
		if kind == b'<' {
			prefix(&mut out, from, token);
			let Some(close) = find(text, token, b">") else {
				from = token + 1;
				continue;
			};
			from = close + 1;
			let mut choice = token + 2;
			let mut plural: u32 = 0;
			while read_input(choice) == b' ' {
				choice += 1;
			}
			let selector = read_input(choice);
			let mut index = -1;
			match selector {
				b'M' | b'm' => gender = 0,
				b'F' | b'f' => gender = 1,
				b'N' | b'n' => gender = 2,
				b'#' => {
					choice += 1;
					index = digit_value(read_input(choice));
					// A digit outside the numbers selects nothing, where
					// the original reads past them.
					let Some(&number) = usize::try_from(index)
						.ok()
						.and_then(|i| cx.es.text_param_numbers.get(i))
					else {
						continue;
					};
					plural = u32::from(number != 1);
				}
				_ => {
					index = digit_value(selector);
					if index >= snippet_state::TEXT_COUNT as i32 {
						continue;
					}
					// One below '0' selects nothing too, as one past the
					// texts does.
					let Ok(i) = usize::try_from(index) else {
						continue;
					};
					gender = cx.es.text_param_colors[i];
					plural = cx.es.text_param_plurals[i];
				}
			}
			choice += 1;
			if index < 0 && read_input(choice).is_ascii_digit() {
				plural = digit_value(read_input(choice)).wrapping_sub(1) as u32;
				choice += 1;
			}
			while read_input(choice) == b' ' {
				choice += 1;
			}
			if read_input(choice) == b':' {
				choice += 1;
			}
			let mut source = Source::Input;
			let mut colons = text
				.get(choice..from)
				.map_or(0, |s| s.iter().filter(|&&b| b == b':').count() as u32);
			if colons == 0
				&& let Some(digit) = first_digit(text, choice)
			{
				source = Source::Parameters;
				choice = usize::from(text[digit] - b'0') * TEXT_SIZE;
				colons = parameter_string(cx.es, choice)
					.iter()
					.filter(|&&b| b == b':')
					.count() as u32;
			}
			let read = |es: &EngineState, at: usize| match source {
				Source::Input => read_input(at),
				Source::Parameters => parameter_byte(es, at),
			};
			let end = match source {
				Source::Input => input.len(),
				Source::Parameters => TEXTS_END,
			};
			let mut skip = colons;
			if colons == 1 {
				skip = u32::from(plural != 0);
			} else if colons == 2 {
				skip = gender;
			} else if colons == 3 {
				skip = u32::from(gender != 0) + if plural != 0 { 2 } else { 0 };
			} else if colons == 5 {
				skip = gender.wrapping_add(if plural != 0 { 3 } else { 0 });
			}
			// A gender past the choices skips past the colons; the skip
			// stops at the end of what it reads, where the original's runs
			// on.
			while skip != 0 && choice < end {
				if read(cx.es, choice) == b':' {
					skip -= 1;
				}
				choice += 1;
			}
			loop {
				let byte = read(cx.es, choice);
				if byte == 0 || byte == b':' || byte == b'>' {
					break;
				}
				out.push(byte);
				choice += 1;
			}
			out.terminate();
			continue;
		}
		let number = kind == b'N' && rest.starts_with(b"$NUMBER");
		let short_number = !number && kind == b'N' && rest.starts_with(b"$NUM");
		let hex = kind == b'H' && rest.starts_with(b"$HEX");
		if number || short_number || hex {
			let offset = if number { 7 } else { 4 };
			let mut index = digit_value(at(offset));
			if short_number && index > 9 {
				index = i32::from(at(offset) as i8) - i32::from(b'7');
				if index < 0 {
					return 14;
				}
			}
			if index >= snippet_state::NUMBER_COUNT as i32 {
				return 14;
			}
			// One below '0' is refused as one past the numbers is.
			let Ok(i) = usize::try_from(index) else {
				return 14;
			};
			prefix(&mut out, from, token);
			from = token + offset + 1;
			// $HEX passes radix 10 too; this is the original's spelling.
			out.append(cx.es.text_param_numbers[i].to_string().as_bytes());
			out.finish_append();
			continue;
		}
		if kind == b'L' && rest.starts_with(b"$LINK") {
			let index = digit_value(at(5));
			if index >= snippet_state::TEXT_COUNT as i32 {
				return 14;
			}
			let Ok(i) = usize::try_from(index) else {
				return 14;
			};
			prefix(&mut out, from, token + 5);
			from = token + 6;
			let link = cx.es.text_param_links[i];
			out.append(b"<");
			out.append(link.text.view());
			out.append(b"=");
			out.append(link.target.to_string().as_bytes());
			out.append(b">");
			out.finish_append();
			continue;
		}
		if kind == b'D' && (rest.starts_with(b"$DROPDOWN") || rest.starts_with(b"$DROPLINK")) {
			let index = digit_value(at(9));
			if index >= snippet_state::TEXT_COUNT as i32 {
				return 14;
			}
			let Ok(i) = usize::try_from(index) else {
				return 14;
			};
			let length = (token - from) as u32;
			prefix(&mut out, from, token);
			from = token + 10;
			for &byte in &text[token..token + 10] {
				out.push(byte);
			}
			out.terminate();
			if let Some(chosen) = dropdown_choice(cx, i) {
				out.append(&chosen);
			}
			// The original reuses its prefix-length local as the suffix
			// string.
			out.append(&[
				b'~',
				(length >> 8) as u8,
				(length >> 16) as u8,
				(length >> 24) as u8,
			]);
			out.finish_append();
			continue;
		}
		let Some(digit) = first_digit(text, token) else {
			return 14;
		};
		prefix(&mut out, from, token);
		from = digit + 1;
		let parameter = usize::from(text[digit] - b'0') * TEXT_SIZE;
		out.append(&parameter_string(cx.es, parameter));
		out.finish_append();
	}
	out.append(&text[from..]);
	if cx.es.language == 1 {
		elide_french_articles(out.buffer);
	}
	0
}

#[cfg(test)]
mod tests {
	use std::fmt::Write as _;

	use civ3_engine::drawing::Font;
	use civ3_engine::graphics::snippets::{
		text_param_int, text_param_link, text_param_list, text_param_string,
	};
	use civ3_engine::regions::WindowId;
	use civ3_engine::snippets::SnippetChoice;
	use civ3_game::dates::say_date;
	use civ3_game::engine::dataio::BlockOwner;
	use civ3_game::game::GameDate;
	use civ3_game::state::{Cx, GameState};

	use super::*;
	use crate::engine::form::GraphicWindow;
	use crate::list_box::ListBoxBase;
	use crate::picker::{ComboBox, ComboBoxClass, ComboBoxRef};
	use crate::popup::BasePopup;
	use crate::state::InterfaceState;

	fn states() -> (Box<GameState>, Box<EngineState>, Box<InterfaceState>) {
		let mut es = Box::new(EngineState::new());
		let gs = GameState::new(&mut es);
		let ui = Box::new(InterfaceState::new(&mut es));
		(gs, es, ui)
	}

	fn escaped(bytes: &[u8]) -> String {
		let mut out = String::new();
		for &b in bytes {
			if (0x20..0x7f).contains(&b) && b != b'\\' {
				out.push(b as char);
			} else {
				write!(out, "\\x{b:02x}").unwrap();
			}
		}
		out
	}

	/// The pickers the drop-downs read, their lists' windows, and the
	/// context menu.
	struct Lists {
		drop: ComboBoxRef,
		drop_list: WindowId,
		popup: WindowId,
		menu: WindowId,
	}

	fn picker(cx: &mut UiCx<'_>) -> ComboBoxRef {
		let picker = cx.ui.windows.make_picker(cx.es, ComboBoxClass::ComboBox);
		ComboBox::construct(cx, picker);
		picker
	}

	/// Test parameters: ten texts, twenty numbers, two links, a picker for a
	/// drop list and one for a popup, and a context menu with three choices.
	fn set_up(cx: &mut UiCx<'_>) -> Lists {
		// The lists' and the menus' measures need a font; one without a jgl
		// font measures 0.
		let font = cx.es.fonts.insert(Font::new());
		cx.es.default_font = Some(font);
		let texts: [(&[u8], i32, i32); 10] = [
			(b"Rome", 1, 0),
			(b"Caesar", 0, 1),
			(b"Athenes", 2, 0),
			(b"one:two", 0, 0),
			(b"ms:fs:mp:fp", 1, 1),
			(b"a:b:c", 3, 0),
			(b"p:q:r", 0, 0),
			(b"x", 0, 0),
			(b"Le Havre", 0, 0),
			(b"", 2, 1),
		];
		for (k, (text, gender, plural)) in texts.into_iter().enumerate() {
			text_param_string(cx.es, k as u32, text, gender, plural);
		}
		let numbers = [
			1,
			5,
			-42,
			0,
			7,
			8,
			9,
			10,
			11,
			12,
			123456,
			13,
			14,
			15,
			0,
			16,
			17,
			18,
			19,
			i32::MIN,
		];
		for (k, n) in numbers.into_iter().enumerate() {
			text_param_int(cx.es, k as u32, n);
		}
		text_param_link(cx.es, 0, b"Bronze Working", 77);
		text_param_link(cx.es, 1, b"Pyramids", -3);

		let drop = picker(cx);
		for (name, id) in [(&b"Alpha"[..], 10), (b"Beta", 11), (b"Gamma", 12)] {
			ComboBox::add_item(cx, drop, Some(name), id);
		}
		ComboBox::set_selected_id(cx, drop, 11);
		text_param_list(cx.es, 0, Some(drop), 11);
		let popup = picker(cx);
		let parent = cx.ui.windows.make::<GraphicWindow>(cx.es).id;
		ComboBox::set_list_overlap(cx, popup, Some(parent));
		ComboBox::add_item(cx, popup, Some(b"Uno"), 1);
		ComboBox::add_item(cx, popup, Some(b"Dos"), 2);
		ComboBox::set_selected_id(cx, popup, 2);
		text_param_list(cx.es, 1, Some(popup), 2);

		let menu = cx.ui.windows.make::<PullDown>(cx.es).id;
		PullDown::construct(cx, menu);
		PullDown::add_item(cx, menu, 1, Some(b"&Open"), false, None);
		PullDown::add_item(cx, menu, 2, Some(b"Save|Ctrl+S"), true, None);
		PullDown::add_item(cx, menu, 5, Some(b"Plain"), false, None);
		for (k, id) in [(3, 2), (4, 1), (5, 5)] {
			cx.es.text_param_choices[k] = SnippetChoice {
				menu: Some(menu.cast()),
				id,
			};
		}
		let popup = cx.ui.windows.pickers[popup].picker.popup.id;
		Lists {
			drop,
			drop_list: cx.ui.windows.pickers[drop].picker.list_box.id,
			popup: BasePopup::choices(cx, popup),
			menu,
		}
	}

	/// Processes the input into a 0x1000-byte buffer initialized with "?" and
	/// formats the result line.
	fn run(cx: &mut UiCx<'_>, lists: &Lists, name: &str, input: &[u8]) -> String {
		let mut output = [0u8; 0x1000];
		output[0] = b'?';
		let r = process_text_snippet(cx, input, &mut output);
		let index = |id: WindowId| cx.ui.windows.part::<ListBoxBase>(id).rows.list.index;
		format!(
			"{name} in={} rc={r} out={} drop={} popup={}",
			escaped(input),
			escaped(until_nul(&output)),
			index(lists.drop_list),
			index(lists.popup)
		)
	}

	#[test]
	fn snippets_match_expected() {
		let (mut gs, mut es, mut ui) = states();
		let cx = &mut UiCx::new(&mut gs, &mut es, &mut ui);
		let lists = set_up(cx);
		let mut cases: Vec<(&str, Vec<u8>)> = [
			("plain", &b"plain text"[..]),
			("dollar", b"cost $$5 and $$"),
			("link_verbatim", b"see $LINK<Rome=1> now"),
			("unclosed", b"open $< never closed"),
			(
				"gender_letters",
				b"$<M:le:la> $<F:le:la> $<N:il:elle:on> $<f:a:b> $<n:a:b:c>",
			),
			("gender_params", b"$<0:il:elle> $<1:il:elle> $<2:a:b:c>"),
			("numeric", b"$<#0:unit:units> $<#1:unit:units> $<#3:x:y>"),
			("numeric_first_gender", b"$<#2:a:b:c> $<#1:a:b:c>"),
			("gender_kept", b"$<F> $<#1:a:b:c:d> $<#0:a:b:c:d>"),
			("plural_digit", b"$<M2:x:y:z:w> $<F1:x:y:z:w> $<N0:x:y:z:w>"),
			(
				"five",
				b"$<4:ms:fs:mp:fp:mn:np> $<0:a:b:c:d:e:f> $<1:a:b:c:d:e:f> $<2:a:b:c:d:e:f>",
			),
			("from_parameter", b"$<0 3> $<1 4> $<M>x 3"),
			("many_colons", b"$<1:a:b:c:d:e:f:g> $<0:a:b:c:d>"),
			("no_colon", b"$<0:just one> $<M:plain> end"),
			(
				"selector_edges",
				b"[$<#>] [$<#>abc:def] [$<>] [$<9:a:b>] [$<  M  :a:b>] [$<#:p:q>]",
			),
			("past_texts", b"[$<:a:b>] [$<A:a:b>]"),
			(
				"numbers",
				b"$NUM0 $NUMBER1 $HEX2 $NUMA $NUMJ $NUM: $NUM@ $NUMBER9 $NUM2x",
			),
			("number_past", b"before $NUM0 then $NUMZ after"),
			("number_first", b"$NUMZ"),
			("hex_past", b"a $HEXK b"),
			("number_past_digits", b"a $NUMBERK b"),
			("links", b"$LINK0 and $LINK1."),
			("link_past", b"x $LINKC y"),
			("droplink", b"Shall we build $DROPLINK0?"),
			("dropdown_popup", b"Research $DROPDOWN1 next"),
			("dropdown_menu", b"$DROPDOWN3 $DROPLINK4 $DROPDOWN5"),
			("drop_past", b"x $DROPDOWNA"),
		]
		.into_iter()
		.map(|(name, input)| (name, input.to_vec()))
		.collect();
		cases.push((
			"drop_suffix",
			[&[b'w'; 300][..], b"$DROPLINK0 end"].concat(),
		));
		cases.push((
			"drop_suffix_2",
			[&[b'v'; 0x203][..], b"$DROPLINK0"].concat(),
		));
		for (name, input) in [
			("parameters", &b"$RULER_TITLE0 of $CITY1, $X8"[..]),
			("no_digit", b"x $X no digits"),
			("later_digit", b"x $X then 5 more"),
			("trailing", b"Trailing $"),
			("empty", b""),
			// A gender past the choices: the skip runs on past the text's
			// NUL into the rest of its buffer, and from one text parameter
			// into the next.
			("gender_past_input", b"$<5:a:b:c>t\0xx:yy:zz"),
			("gender_past_parameter", b"$<5 5>"),
		] {
			cases.push((name, input.to_vec()));
		}
		let mut out = String::new();
		for (name, input) in &cases {
			writeln!(out, "{}", run(cx, &lists, name, input)).unwrap();
		}
		cx.es.language = 1;
		for (name, input) in [
			(
				"french",
				&b"Palais de Athenes, La ile, Le hameau, pres le arbre la eglise, De Orleans; $CITY8 de $CITY8"[..],
			),
			("french_none", b"de la le Le La De x"),
			("french_ends", b"vu de h"),
		] {
			writeln!(out, "{}", run(cx, &lists, name, input)).unwrap();
		}
		cx.es.language = 0;
		writeln!(
			out,
			"{}",
			run(cx, &lists, "not_french", b"Palais de Athenes")
		)
		.unwrap();

		let expected = include_str!("snippets_expected.txt");
		for (k, (got, want)) in out.lines().zip(expected.lines()).enumerate() {
			assert_eq!(got, want, "line {}", k + 1);
		}
		assert_eq!(out.lines().count(), expected.lines().count(), "{out}");
	}

	/// Verifies that `say_date` writes formatted text and its NUL in place
	/// over existing bytes (such as a city's founding date loaded from a save),
	/// leaving trailing bytes untouched and preserving the text when the unit
	/// is not one of the three known types.
	#[test]
	fn a_dates_text_keeps_its_bytes_after_the_nul() {
		let (mut gs, mut es, mut ui) = states();
		es.text_buffer.reset(0xc320);
		let mut labels = vec![None; 0x400];
		for (index, text) in [
			(0x12a, &b"BC"[..]),
			(0x12b, b"AD"),
			(0xbf8 / 4 + 2, b"March"),
			(0xc28 / 4, b"$NUM0 $0"),
			(0xc2c / 4, b"$1 $NUM0 $0"),
			(0xc30 / 4, b"Week $NUM1, $NUM0 $0"),
		] {
			labels[index] = es.text_buffer.add(text);
		}
		gs.text_labels = Some(labels);
		// Each date: its text (the rest of its buffer 0x80 plus the byte's
		// place), unit, month, week and year; then the text appended and the
		// date's text's bytes as far as the recorded ones differ from that
		// fill.
		type DateCase = (
			&'static [u8],
			i32,
			i32,
			i32,
			i32,
			&'static [u8],
			&'static str,
		);
		let cases: [DateCase; 6] = [
			(b"4000 BC", 0, 0, 0, 10, b"10 AD", "3130204144004300"),
			(b"1 AD", 0, 0, 0, -4000, b"4000 BC", "3430303020424300"),
			(b"", 0, 0, 0, 0, b"1 AD", "3120414400"),
			(
				b"4000 BC",
				1,
				2,
				0,
				1850,
				b"March 1850 AD",
				"4d61726368203138353020414400",
			),
			(
				b"x",
				2,
				0,
				4,
				1942,
				b"Week 5, 1942 AD",
				"5765656b20352c203139343220414400",
			),
			(b"kept", 3, 0, 0, 7, b"kept", "6b65707400"),
		];
		let fill = |k: usize| 0x80 + k as u8;
		for (text, unit, month, week, year, appended, head) in cases {
			let mut date = GameDate::new(&gs, BlockOwner::Frame, 0);
			for (k, byte) in date.text.data_mut().iter_mut().enumerate() {
				*byte = fill(k);
			}
			date.text.data_mut()[..text.len()].copy_from_slice(text);
			date.text.data_mut()[text.len()] = 0;
			(date.unit, date.month, date.week, date.year) = (unit, month, week, year);
			let mut out = [0u8; 0x100];
			out[0] = b'<';
			say_date(
				&mut Cx {
					gs: &mut gs,
					es: &mut es,
					ui: &mut *ui,
				},
				&mut out,
				&mut date,
			);
			let mut want: Vec<u8> = (0..head.len() / 2)
				.map(|k| u8::from_str_radix(&head[2 * k..2 * k + 2], 16).unwrap())
				.collect();
			want.extend((want.len()..0x40).map(fill));
			assert_eq!(until_nul(&out), [&b"<"[..], appended].concat());
			assert_eq!(date.text.data()[..], want[..], "{}", escaped(text));
		}
	}

	/// The input processed into a buffer of `size` bytes, zeroed.
	fn expanded(cx: &mut UiCx<'_>, input: &[u8], size: usize) -> (u32, Vec<u8>) {
		let mut output = vec![0u8; size];
		let r = process_text_snippet(cx, input, &mut output);
		(r, output)
	}

	#[test]
	fn a_digit_outside_the_parameters_reads_none() {
		let (mut gs, mut es, mut ui) = states();
		let cx = &mut UiCx::new(&mut gs, &mut es, &mut ui);
		let lists = set_up(cx);
		// Below '0', the commands are refused as past their arrays are,
		// before they write.
		for input in [
			&b"a $NUM"[..],
			b"a $NUMBER",
			b"a $NUM!",
			b"a $HEX ",
			b"a $LINK ",
			b"a $DROPDOWN",
			b"a $DROPLINK\x80",
		] {
			assert!(
				run(cx, &lists, "x", input).contains(" rc=14 out=? "),
				"{}",
				escaped(input)
			);
		}
		// The selectors select nothing.
		let (r, out) = expanded(
			cx,
			b"[$<!:a:b>] [$<# :a:b>] [$<#Z:a:b>] [$<\x80:a:b>] [$<#1:a:b>]",
			0x100,
		);
		assert_eq!((r, until_nul(&out)), (0, &b"[] [] [] [] [b]"[..]));
	}

	#[test]
	fn a_skip_past_the_colons_stops_at_the_end() {
		let (mut gs, mut es, mut ui) = states();
		let cx = &mut UiCx::new(&mut gs, &mut es, &mut ui);
		set_up(cx);
		text_param_string(cx.es, 7, b"x", 9, 0);
		text_param_string(cx.es, 9, b"a:b:c", 9, 0);
		// The input's slice ends before a ninth colon; the parameters' strings
		// end before one too.
		let (r, out) = expanded(cx, b"[$<7:a:b:c>] [$<9 9>]", 0x100);
		assert_eq!((r, until_nul(&out)), (0, &b"[] []"[..]));
	}

	#[test]
	fn a_text_past_its_buffer_is_cut() {
		let (mut gs, mut es, mut ui) = states();
		let cx = &mut UiCx::new(&mut gs, &mut es, &mut ui);
		set_up(cx);
		for input in [
			&b"plain text"[..],
			b"$CITY1 and more",
			b"x $<0:il:elle> y $<5 5> z",
			b"$LINK0 then $NUM10 end",
			b"Shall we $DROPLINK0 or $DROPDOWN3?",
		] {
			let (r, whole) = expanded(cx, input, 0x100);
			assert_eq!(r, 0);
			let length = until_nul(&whole).len();
			for size in 0..=length + 1 {
				let (r, cut) = expanded(cx, input, size);
				assert_eq!((r, &cut[..]), (0, &whole[..size]), "{}", escaped(input));
			}
		}
	}

	#[test]
	fn a_drop_down_of_no_choice_takes_none() {
		let (mut gs, mut es, mut ui) = states();
		let cx = &mut UiCx::new(&mut gs, &mut es, &mut ui);
		let lists = set_up(cx);
		// A picker whose choice is no row of its list.
		let lost = picker(cx);
		ComboBox::add_item(cx, lost, Some(b"Only"), 1);
		ComboBox::set_selected_id(cx, lost, 99);
		text_param_list(cx.es, 6, Some(lost), 99);
		// A menu's choice of an id it lacks, and of its separator, which
		// has no text.
		PullDown::add_separator(cx, lists.menu, 9);
		for (k, id) in [(7, 42), (8, 9)] {
			cx.es.text_param_choices[k] = SnippetChoice {
				menu: Some(lists.menu.cast()),
				id,
			};
		}
		// Index 2 has neither a picker nor a menu.
		let (r, out) = expanded(
			cx,
			b"[$DROPLINK2] [$DROPLINK6] [$DROPDOWN7] [$DROPDOWN8] [$DROPLINK0]",
			0x100,
		);
		assert_eq!(
			(r, until_nul(&out)),
			(
				0,
				&b"[$DROPLINK2~] [$DROPLINK6~] [$DROPDOWN7~] [$DROPDOWN8~] [$DROPLINK0Beta~]"[..]
			)
		);
		assert_eq!(cx.ui.windows.pickers[lists.drop].picker.selected_id, 11);
	}
}
