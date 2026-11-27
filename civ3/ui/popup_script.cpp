// The popup's script reader: its slot 0x170, which fills a popup from a
// section of the script (Text\script.txt): its lines of text, its choices or
// a text field's lines, and the '#' words that set its look, its choices'
// kind, its sounds, its picture and its buttons' texts.
#include "civ3/crt/strings.h"
#include "civ3/engine/native/files.h"
#include "civ3/engine/native/pcx.h"
#include "civ3/engine/native/snippets.h"
#include "civ3/engine/native/sprites.h"
#include "civ3/engine/native/text_fields.h"
#include "civ3/engine/snippets.h"
#include "civ3/ui/native/popup_choices_parts.h"
#include "civ3/ui/native/popup_setters.h"
#include "civ3/ui/native/text_field_group.h"

namespace civ3::ui {
namespace {

using Choices = PopupChoicesStorage;

// The script's words (script_keywords, as script_keyword numbers them).
enum Word : int32_t {
	none = -1, xs, ys, x, y, col, caption, checkbox, editbox, listbox, active, text, itemlist, itemindex,
	button, extra, wave, vol, pitch, fade, pan, sprite, comment, ok_text, cancel_text,
};

constexpr uint32_t template_kept = 0x80, field_size = 0x1000;
constexpr uint32_t depth = 0x1028;

} // namespace

uint32_t popup_read_script(rc::Cpu& c, Popup self, gaddr<const char> path, gaddr<const char> key, int32_t choice,
                           gaddr<const char> text, uint32_t flags, gaddr<Window> owner_frame) {
	// The original's snippet buffer and the cursor passed to script_keyword.

	civ3::storage_t<char[field_size]> line_storage{};
	const Text<field_size> line = civ3::local_view<char[field_size]>(line_storage);
	civ3::storage_t<gaddr<int8_t>> rest_storage{};
	const Ptr<Field<int8_t>> rest = civ3::local_view<gaddr<int8_t>>(rest_storage);
	const gaddr<char> expanded_line(line.ptr());
	const Choices choices = self.choices_storage();
	const auto number = [&](gaddr<char> value) { return crt::read_decimal(c, value); };

	self.script_path().set(path);
	self.script_key().set(key);
	self.script_choice() = choice;
	self.script_text().set(text);
	self.script_flags() = flags;
	self.script_frame().set(owner_frame);
	bool in_text = true, numbered = false;
	int32_t next_id = 0;
	const bool kept = flags & template_kept;
	if (!kept) direct_at<popup_reset>(c, depth, self);
	choices.kind() = flags & 1 ? Choices::check_kind : flags & 2 ? Choices::list_kind :
	                 flags & 4 ? Choices::text_kind : Choices::radio_kind;
	if (!kept) {
		if (const uint32_t error = direct_at<popup_clear_choices>(c, depth, self, flags, 0)) return error;
	}
	if (!(flags & Popup::in_owner)) self.owner() = 0;
	if (owner_frame) {
		direct_at<engine::window_shown>(c, depth, Window(c, owner_frame));
		self.frame().set(owner_frame.as<Form>());
	}
	self.preset() = choice;
	if (!key) return 3;
	if (text) direct_at<text_field_group_set_label>(c, depth, choices.text_fields(), text, 0);
	if (!path) path = script_path(c).ptr().as<const char>();
	if (direct_at<engine::text_open>(c, depth, path, key)) return 1;

	for (;;) {
		const gaddr<char> read = direct_at<engine::text_read_line>(c, depth);
		if (!read) return 1;
		if (!Bytes(c, read).at<int8_t>(0)) {
			in_text = false;
			continue;
		}
		line.bytes()[0] = 0;
		direct_at<engine::process_text_snippet>(c, depth, read.as<const char>(), expanded_line);
		if (line.bytes()[0] != '#') {
			// A line of the text, of a text field, or a choice (of the id
			// itemindex gave, or the next row's).
			if (in_text) {
				direct_at<popup_add_text>(c, depth, self, expanded_line.as<const char>(), false);
			} else if (self.flags() & Choices::text_kind) {
				gaddr<const char> buffer;
				if (static_cast<int32_t>(direct_at<popup_choices_count>(c, depth, choices)) >= static_cast<int32_t>(TextFieldGroup::count))
					buffer = 0;
				else if (text && !direct_at<popup_choices_count>(c, depth, choices))
					buffer = text;
				else {
					const uint32_t index = direct_at<popup_choices_count>(c, depth, choices);
					buffer = snippet_state::strings(c)[index].ptr().as<const char>();
				}
				direct_at<text_field_group_add>(c, depth, choices.text_fields(), expanded_line.as<const char>(), buffer,
				                                static_cast<uint32_t>(choice));
			} else if (numbered) {
				direct_at<popup_add_choice>(c, depth, self.choices(), expanded_line.as<const char>(), next_id);
				numbered = false;
			} else {
				direct_at<popup_add_choice>(c, depth, self.choices(), expanded_line.as<const char>(),
				                            choices.virtual_part().rows().count().get());
			}
			continue;
		}

		rest.set((Bytes(c, expanded_line) + 1).ptr().as<int8_t>());
		const int32_t word = direct_at<engine::script_keyword>(c, depth, rest.ptr().as<gaddr<char>>());
		const gaddr<char> argument = rest.get().as<char>();
		// A leading 2 selects the hidden transition's record.
		const auto sound = [&](gaddr<char>& at) {
			at = argument;
			if (Bytes(c, at).at<int8_t>(0) != '2') return self.choices_shown();
			at = (Bytes(c, at) + 1).ptr<char>();
			direct_at<engine::string_trim>(c, depth, at);
			return self.choices_hidden();
		};
		gaddr<char> at;
		switch (word) {
		case Word::none:
			if (Bytes(c, argument).at<int8_t>(0) == '#') break;
			if (!(self.read_directive_at(c, depth, argument) & 0xff)) {
				direct_at<engine::text_close>(c, depth);
				return 0;
			}
			break;
		case Word::xs:
			if (!self.owner()) direct_at<popup_set_choice_height>(c, depth, self, number(argument));
			break;
		case Word::ys:
			if (!self.owner()) direct_at<popup_set_choice_spacing>(c, depth, self, number(argument));
			break;
		case Word::x:
			direct_at<popup_set_position>(c, depth, self, number(argument), Popup::keep);
			break;
		case Word::y:
			direct_at<popup_set_position>(c, depth, self, Popup::keep, number(argument));
			break;
		case Word::col:
			choices.virtual_part().column_count() = number(argument);
			break;
		case Word::caption:
			direct_at<popup_set_title>(c, depth, self, argument.as<const char>());
			break;
		case Word::checkbox:
		case Word::listbox: {
			const uint32_t kind = word == Word::checkbox ? Choices::check_kind : Choices::list_kind;
			self.flags() = self.flags() | kind;
			choices.kind() = kind;
			if (const int32_t rows = number(argument)) choices.virtual_part().most_column_rows() = rows;
			break;
		}
		case Word::editbox:
			self.flags() = self.flags() | 4;
			choices.kind() = Choices::text_kind;
			break;
		case Word::active:
			self.preset() = number(argument);
			break;
		case Word::text:
			in_text = true;
			break;
		case Word::itemlist:
			in_text = false;
			break;
		case Word::itemindex:
			numbered = true;
			next_id = number(argument);
			break;
		case Word::button:
			direct_at<popup_add_script_button>(c, depth, self, argument.as<const char>());
			break;
		case Word::extra:
			self.unknown_1f84() = static_cast<uint32_t>(number(argument));
			break;
		case Word::wave: {
			const PopupSound to = sound(at);
			// The C runtime's isdigit of the (signed) character.
			if (civ3::crt::is_digit(static_cast<int8_t>(Bytes(c, at).at<int8_t>(0).get()))) {
				to.number() = number(at);
			} else {
				to.file().bytes()[0] = 0;
				civ3::bytes_of(to.file()).strcpy(Bytes(c, at));
			}
			break;
		}
		case Word::vol: {
			const PopupSound to = sound(at);
			to.volume() = number(at);
			break;
		}
		case Word::pitch: {
			const PopupSound to = sound(at);
			to.pitch() = number(at);
			break;
		}
		case Word::fade: {
			const PopupSound to = sound(at);
			to.fade() = number(at);
			break;
		}
		case Word::pan: {
			const PopupSound to = sound(at);
			to.pan() = number(at);
			break;
		}
		case Word::sprite: {
			civ3::storage_t<uint32_t> width_storage{};
			const Local<uint32_t> width = civ3::local_view<uint32_t>(width_storage);
			civ3::storage_t<uint32_t> height_storage{};
			const Local<uint32_t> height = civ3::local_view<uint32_t>(height_storage);
			const gaddr<const char> path = argument.as<const char>();
			if (direct_at<engine::pcx_image_size>(c, depth, path, width.ptr(), height.ptr())) break;
			const Sprite picture = self.picture_sprite();
			if (!direct_at<engine::sprite_defer_file>(c, depth, picture, path, width.get(), height.get()))
				self.unknown_13d8() = picture.ptr();
			break;
		}
		case Word::comment:
			break;
		case Word::ok_text:
			direct_at<popup_set_ok_button_text>(c, depth, self, argument.as<const char>());
			direct_at<popup_set_ok_tooltip>(c, depth, self, argument.as<const char>());
			break;
		case Word::cancel_text:
			direct_at<popup_set_cancel_button_text>(c, depth, self, argument.as<const char>());
			direct_at<popup_set_cancel_tooltip>(c, depth, self, argument.as<const char>());
			break;
		}
	}
}

} // namespace civ3::ui

CIV3_ADAPTER(popup_read_script, civ3::ui::popup_read_script);
