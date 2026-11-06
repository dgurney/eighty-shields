// The popup's script reader (docs/re/engine-controls.md, "The popup's
// script"): its slot 0x170, which fills a popup from a section of the
// script (Text\script.txt): its lines of text, its choices or a text
// field's lines, and the '#' words that set its look, its choices' kind,
// its sounds, its picture and its buttons' texts.
#include "civ3/crt/strings.h"
#include "civ3/override.h"
#include "civ3/ui/popup.h"

CIV3_HAND_WRITTEN(popup_base_destruct);
CIV3_HAND_WRITTEN(popup_clear_choices);
CIV3_HAND_WRITTEN(window_shown);
CIV3_RECOMPILED(text_field_group_set_label);
CIV3_HAND_WRITTEN(text_open);
CIV3_HAND_WRITTEN(text_read_line);
CIV3_HAND_WRITTEN(text_close);
CIV3_HAND_WRITTEN(process_text_snippet);
CIV3_HAND_WRITTEN(script_keyword);
CIV3_HAND_WRITTEN(popup_set_choice_height);
CIV3_HAND_WRITTEN(popup_set_choice_spacing);
CIV3_HAND_WRITTEN(popup_set_position);
CIV3_HAND_WRITTEN(popup_set_title);
CIV3_HAND_WRITTEN(popup_add_line);
CIV3_HAND_WRITTEN(popup_add_text);
CIV3_HAND_WRITTEN(popup_add_choice);
CIV3_HAND_WRITTEN(popup_set_ok_button_text);
CIV3_HAND_WRITTEN(popup_set_ok_tooltip);
CIV3_HAND_WRITTEN(popup_set_cancel_button_text);
CIV3_HAND_WRITTEN(popup_set_cancel_tooltip);
CIV3_HAND_WRITTEN(string_trim);
CIV3_RECOMPILED(crt_isdigit);
CIV3_RECOMPILED(pcx_image_size);
CIV3_HAND_WRITTEN(sprite_defer_file);
CIV3_RECOMPILED(popup_choices_count);
CIV3_HAND_WRITTEN(text_field_init);

namespace civ3::ui {
namespace {

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
uint32_t rd32(const rc::Cpu& c, uint32_t a) { return rc::rd32(c.mem, a); }

// The script's words (script_keywords, as script_keyword numbers them).
enum Word : int32_t {
	none = -1, xs, ys, x, y, col, caption, checkbox, editbox, listbox, active, text, itemlist, itemindex,
	button, extra, wave, vol, pitch, fade, pan, sprite, comment, ok_text, cancel_text,
};

// The reader's locals whose addresses it passes, from its entry's stack
// pointer: the line's rest after its word, the sprite's file's two
// numbers and the line with its text parameters put in (0x1000 bytes).
// Its calls go below them.
constexpr uint32_t rest_at = 0x1018, sprite_b_at = 0x100c, sprite_a_at = 0x1004, line_at = 0x1000;
constexpr uint32_t depth = 0x1028;

// The popup's slot that a line of an unknown '#' word goes to: non-zero
// (al) if the popup takes it (the game's popup form's advisor words);
// otherwise the section ends there.
constexpr uint32_t slot_word = 0x1ac;
// The choices' list part: its columns and its rows' height (the words col,
// checkbox and listbox) [guess], and the count of its rows.
constexpr uint32_t part_columns = 0x50, part_row_height = 0x54, part_row_count = 0xd0;
constexpr uint32_t choices_kind_at = 0x166c, text_field_at = 0x15e4;
// The sounds of the choices' showing and hiding (choices_shown, choices_hidden,
// 0x118 bytes each): the wave's file, or its number, and its volume, fade,
// pitch and pan.
constexpr uint32_t sound_at = 0x1ce8, sound_size = 0x118, sound_number = 0x104, sound_volume = 0x108,
                   sound_fade = 0x10c, sound_pitch = 0x110, sound_pan = 0x114;
// The flags that make the text a text field's (4) and that keep what the
// popup has (0x80); the section's lines are a text field's beyond its
// ten fields, which take entered_text's buffers of 0x1000 bytes.
constexpr uint32_t flag_kept = 0x80, fields = 10, field_size = 0x1000;

} // namespace

uint32_t popup_read_script(rc::Cpu& c, Popup self, uint32_t path, uint32_t key, int32_t choice, uint32_t text,
                           uint32_t flags, uint32_t frame) {
	const uint32_t entry = c.esp;
	const uint32_t rest = entry - rest_at, line = entry - line_at;
	const uint32_t choices = self.addr + Popup::choices_at;
	const auto part = [&] { return choices + 4 + rd32(c, rd32(c, choices + 4) + 8); };
	const auto method = [&](rc::HostFn fn, uint32_t that, std::initializer_list<uint32_t> args = {}) {
		return method_at(c, depth, fn, that, args);
	};
	const auto call_c = [&](rc::HostFn fn, std::initializer_list<uint32_t> args = {}) {
		return call_at(c, depth, fn, args);
	};
	const auto number = [&](uint32_t s) { return crt::read_decimal(c, s); };

	self.script_path() = path;
	self.script_key() = key;
	self.script_choice() = choice;
	self.script_text() = text;
	self.script_flags() = flags;
	self.script_frame() = frame;
	bool in_text = true, numbered = false;
	int32_t next_id = 0;
	const bool kept = flags & flag_kept;
	if (!kept) direct_at<popup_base_destruct>(c, depth, self);
	rc::wr32(c.mem, self.addr + choices_kind_at, flags & 1 ? 1 : flags & 2 ? 2 : flags & 4 ? 4 : 0x10);
	if (!kept) {
		if (const uint32_t error = direct_at<popup_clear_choices>(c, depth, self, flags, 0)) return error;
	}
	if (!(flags & Popup::in_owner)) self.owner() = 0;
	if (frame) {
		method(civ3_window_shown, frame);
		self.frame().set(frame);
	}
	self.unknown_5c4() = choice;
	if (!key) return 3;
	if (text) method(civ3_text_field_group_set_label, self.addr + text_field_at, {text, 0});
	if (call_c(civ3_text_open, {path ? path : globals::script_path, key})) return 1;

	for (;;) {
		const uint32_t read = call_c(civ3_text_read_line);
		if (!read) return 1;
		if (!rc::rd8(c.mem, read)) {
			in_text = false;
			continue;
		}
		rc::wr8(c.mem, line, 0);
		call_c(civ3_process_text_snippet, {read, line});
		if (rc::rd8(c.mem, line) != '#') {
			// A line of the text, of a text field, or a choice (of the id
			// itemindex gave, or the next row's).
			if (in_text) {
				method(civ3_popup_add_text, self.addr, {line, 0});
			} else if (self.flags() & 4) {
				const uint32_t field = self.addr + text_field_at;
				uint32_t buffer;
				if (static_cast<int32_t>(method(civ3_popup_choices_count, choices)) >= static_cast<int32_t>(fields))
					buffer = 0;
				else if (text && !method(civ3_popup_choices_count, choices))
					buffer = text;
				else
					buffer = globals::entered_text + method(civ3_popup_choices_count, choices) * field_size;
				method(civ3_text_field_init, field, {line, buffer, u32(choice)});
			} else if (numbered) {
				method(civ3_popup_add_choice, choices, {line, u32(next_id)});
				numbered = false;
			} else {
				method(civ3_popup_add_choice, choices, {line, rd32(c, part() + part_row_count)});
			}
			continue;
		}

		rc::wr32(c.mem, rest, line + 1);
		const auto word = static_cast<int32_t>(call_c(civ3_script_keyword, {rest}));
		const uint32_t s = rd32(c, rest);
		// The sound words' second sound (a leading '2'), and their rest.
		const auto sound = [&](uint32_t& at) {
			at = s;
			if (rc::rd8(c.mem, at) != '2') return self.addr + sound_at;
			++at;
			call_c(civ3_string_trim, {at});
			return self.addr + sound_at + sound_size;
		};
		uint32_t at;
		switch (word) {
		case Word::none:
			if (rc::rd8(c.mem, s) == '#') break;
			if (!(virtual_at(c, depth, self.addr, slot_word, {s}) & 0xff)) {
				call_c(civ3_text_close);
				return 0;
			}
			break;
		case Word::xs:
			if (!self.owner()) method(civ3_popup_set_choice_height, self.addr, {u32(number(s))});
			break;
		case Word::ys:
			if (!self.owner()) method(civ3_popup_set_choice_spacing, self.addr, {u32(number(s))});
			break;
		case Word::x:
			method(civ3_popup_set_position, self.addr, {u32(number(s)), u32(Popup::keep)});
			break;
		case Word::y:
			method(civ3_popup_set_position, self.addr, {u32(Popup::keep), u32(number(s))});
			break;
		case Word::col:
			rc::wr32(c.mem, part() + part_columns, u32(number(s)));
			break;
		case Word::caption:
			method(civ3_popup_set_title, self.addr, {s});
			break;
		case Word::checkbox:
		case Word::listbox: {
			const uint32_t kind = word == Word::checkbox ? 1 : 2;
			self.flags() = self.flags() | kind;
			rc::wr32(c.mem, self.addr + choices_kind_at, kind);
			if (number(s)) rc::wr32(c.mem, part() + part_row_height, u32(number(s)));
			break;
		}
		case Word::editbox:
			self.flags() = self.flags() | 4;
			rc::wr32(c.mem, self.addr + choices_kind_at, 4);
			break;
		case Word::active:
			self.unknown_5c4() = number(s);
			break;
		case Word::text:
			in_text = true;
			break;
		case Word::itemlist:
			in_text = false;
			break;
		case Word::itemindex:
			numbered = true;
			next_id = number(s);
			break;
		case Word::button:
			method(civ3_popup_add_line, self.addr, {s});
			break;
		case Word::extra:
			self.unknown_1f84() = u32(number(s));
			break;
		case Word::wave: {
			const uint32_t to = sound(at);
			// The C runtime's isdigit of the (signed) character.
			if (call_c(civ3_crt_isdigit, {u32(static_cast<int8_t>(rc::rd8(c.mem, at)))})) {
				rc::wr32(c.mem, to + sound_number, u32(number(at)));
			} else {
				rc::wr8(c.mem, to, 0);
				copy_str(c, to, at);
			}
			break;
		}
		case Word::vol: {
			const uint32_t to = sound(at);
			rc::wr32(c.mem, to + sound_volume, u32(number(at)));
			break;
		}
		case Word::pitch: {
			const uint32_t to = sound(at);
			rc::wr32(c.mem, to + sound_pitch, u32(number(at)));
			break;
		}
		case Word::fade: {
			const uint32_t to = sound(at);
			rc::wr32(c.mem, to + sound_fade, u32(number(at)));
			break;
		}
		case Word::pan: {
			const uint32_t to = sound(at);
			rc::wr32(c.mem, to + sound_pan, u32(number(at)));
			break;
		}
		case Word::sprite: {
			const uint32_t a = entry - sprite_a_at, b = entry - sprite_b_at;
			if (call_c(civ3_pcx_image_size, {s, a, b})) break;
			const uint32_t picture = self.addr + Popup::unknown_13a8_at;
			if (!method(civ3_sprite_defer_file, picture, {s, rd32(c, a), rd32(c, b)}))
				self.unknown_13d8() = static_cast<int32_t>(picture);
			break;
		}
		case Word::comment:
			break;
		case Word::ok_text:
			method(civ3_popup_set_ok_button_text, self.addr, {s});
			method(civ3_popup_set_ok_tooltip, self.addr, {s});
			break;
		case Word::cancel_text:
			method(civ3_popup_set_cancel_button_text, self.addr, {s});
			method(civ3_popup_set_cancel_tooltip, self.addr, {s});
			break;
		}
	}
}

} // namespace civ3::ui

CIV3_ADAPTER(popup_read_script, civ3::ui::popup_read_script);
