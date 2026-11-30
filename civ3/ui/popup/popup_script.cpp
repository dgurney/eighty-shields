// The popup's script reader: its slot 0x170, which fills a popup from a
// section of the script (Text\script.txt): its lines of text, its choices or
// a text field's lines, and the '#' words that set its look, its choices'
// kind, its sounds, its picture and its buttons' texts.
#include "civ3/crt/strings.h"
#include "civ3/engine/files.h"
#include "civ3/engine/pcx.h"
#include "civ3/engine/snippets.h"
#include "civ3/engine/sprites.h"
#include "civ3/engine/text.h"
#include "civ3/ui/popup.h"
#include "civ3/ui/text_field_group.h"
#include "civ3/engine/state.h"
#include "civ3/ui/state.h"
#include "civ3/text.h"

namespace civ3::ui {
namespace {

using Choices = PopupChoices;

// The script's words (script_keywords, as script_keyword numbers them).
enum Word : int32_t {
	none = -1, xs, ys, x, y, col, caption, checkbox, editbox, listbox, active, text, itemlist, itemindex,
	button, extra, wave, vol, pitch, fade, pan, sprite, comment, ok_text, cancel_text,
};

constexpr uint32_t template_kept = 0x80, field_size = 0x1000;

} // namespace

} // namespace civ3::ui

uint32_t civ3::Popup::load_script(const char* path, const char* key, int32_t choice, const char* text, uint32_t flags, Window* owner_frame) {
	Popup* self = this;
	// The original's snippet buffer and the cursor passed to script_keyword.

	civ3::FixedString<ui::field_size> line{};
	int8_t* rest_storage{};
	auto&& rest = rest_storage;
	char* const expanded_line(line.ptr());
	ui::Choices* choices = &self->choices_storage;
	const auto number = [&](char* value) { return crt::read_decimal(value); };

	self->script_path = path;
	self->script_key = key;
	self->script_choice = choice;
	self->script_text = text;
	self->script_flags = flags;
	self->script_frame = owner_frame;
	bool in_text = true, numbered = false;
	int32_t next_id = 0;
	const bool kept = flags & ui::template_kept;
	if (!kept) self->reset_popup();
	choices->kind = flags & 1 ? ui::Choices::check_kind : flags & 2 ? ui::Choices::list_kind :
	                 flags & 4 ? ui::Choices::text_kind : ui::Choices::radio_kind;
	if (!kept) {
		if (const uint32_t error = self->clear_choices(flags, 0)) return error;
	}
	if (!(flags & Popup::in_owner)) self->owner = 0;
	if (owner_frame) {
		engine::window_shown(static_cast<Window*>(owner_frame));
		self->frame = static_cast<Form*>(owner_frame);
	}
	self->preset = choice;
	if (!key) return 3;
	if (text) choices->text_fields()->set_label(text, 0);
	if (!path) path = static_cast<const char*>(civ3::script_path().ptr());
	if (engine::text_open(path, key)) return 1;

	for (;;) {
		char* const read = engine::text_read_line();
		if (!read) return 1;
		if (!read[0]) {
			in_text = false;
			continue;
		}
		line[0] = 0;
		engine::process_text_snippet(static_cast<const char*>(read), expanded_line);
		if (line[0] != '#') {
			// A line of the text, of a text field, or a choice (of the id
			// itemindex gave, or the next row's).
			if (in_text) {
				self->add_text(static_cast<const char*>(expanded_line), false);
			} else if (self->flags & ui::Choices::text_kind) {
				const char* buffer;
				if (static_cast<int32_t>(choices->choice_count()) >= static_cast<int32_t>(TextFieldGroup::count))
					buffer = 0;
				else if (text && !choices->choice_count())
					buffer = text;
				else {
					const uint32_t index = choices->choice_count();
					buffer = static_cast<const char*>(snippet_state::entered_text()[static_cast<int32_t>(index)].ptr());
				}
				choices->text_fields()->add(static_cast<const char*>(expanded_line), buffer, static_cast<uint32_t>(choice));
			} else if (numbered) {
				self->choices()->add_choice(static_cast<const char*>(expanded_line), next_id);
				numbered = false;
			} else {
				self->choices()->add_choice(static_cast<const char*>(expanded_line), choices->virtual_part()->rows.count);
			}
			continue;
		}

		rest = reinterpret_cast<int8_t*>((expanded_line + 1));
		const int32_t word = engine::script_keyword(reinterpret_cast<char**>(&rest));
		char* const argument = reinterpret_cast<char*>(rest);
		// A leading 2 selects the hidden transition's record.
		const auto sound = [&](char*& at) -> PopupSound* {
			at = argument;
			if (at[0] != '2') return &self->choices_shown;
			at = at + 1;
			engine::string_trim(at);
			return &self->choices_hidden;
		};
		char* at;
		switch (word) {
		case ui::Word::none:
			if (argument[0] == '#') break;
			if (!(self->read_directive(argument) & 0xff)) {
				engine::text_close();
				return 0;
			}
			break;
		case ui::Word::xs:
			if (!self->owner) self->set_choice_height(number(argument));
			break;
		case ui::Word::ys:
			if (!self->owner) self->set_choice_spacing(number(argument));
			break;
		case ui::Word::x:
			self->set_position(number(argument), Popup::keep);
			break;
		case ui::Word::y:
			self->set_position(Popup::keep, number(argument));
			break;
		case ui::Word::col:
			choices->virtual_part()->column_count = number(argument);
			break;
		case ui::Word::caption:
			self->set_title(static_cast<const char*>(argument));
			break;
		case ui::Word::checkbox:
		case ui::Word::listbox: {
			const uint32_t kind = word == ui::Word::checkbox ? ui::Choices::check_kind : ui::Choices::list_kind;
			self->flags = self->flags | kind;
			choices->kind = kind;
			if (const int32_t rows = number(argument)) choices->virtual_part()->most_column_rows = rows;
			break;
		}
		case ui::Word::editbox:
			self->flags = self->flags | 4;
			choices->kind = ui::Choices::text_kind;
			break;
		case ui::Word::active:
			self->preset = number(argument);
			break;
		case ui::Word::text:
			in_text = true;
			break;
		case ui::Word::itemlist:
			in_text = false;
			break;
		case ui::Word::itemindex:
			numbered = true;
			next_id = number(argument);
			break;
		case ui::Word::button:
			self->add_script_button(static_cast<const char*>(argument));
			break;
		case ui::Word::extra:
			self->unknown_1f84 = static_cast<uint32_t>(number(argument));
			break;
		case ui::Word::wave: {
			PopupSound* to = sound(at);
			// The C runtime's isdigit of the (signed) character.
			if (civ3::crt::is_digit(static_cast<int8_t>(at[0]))) {
				to->number = number(at);
			} else {
				to->file[0] = 0;
				to->file.assign(cstr::view(at));
			}
			break;
		}
		case ui::Word::vol: {
			PopupSound* to = sound(at);
			to->volume = number(at);
			break;
		}
		case ui::Word::pitch: {
			PopupSound* to = sound(at);
			to->pitch = number(at);
			break;
		}
		case ui::Word::fade: {
			PopupSound* to = sound(at);
			to->fade = number(at);
			break;
		}
		case ui::Word::pan: {
			PopupSound* to = sound(at);
			to->pan = number(at);
			break;
		}
		case ui::Word::sprite: {
			uint32_t width{};
			uint32_t height{};
			const char* const path = static_cast<const char*>(argument);
			if (engine::pcx_image_size(path, &width, &height)) break;
			Sprite* picture = &self->picture_sprite;
			if (!engine::sprite_defer_file(picture, path, width, height))
				self->unknown_13d8 = picture;
			break;
		}
		case ui::Word::comment:
			break;
		case ui::Word::ok_text:
			self->set_ok_button_text(static_cast<const char*>(argument));
			self->set_ok_tooltip(static_cast<const char*>(argument));
			break;
		case ui::Word::cancel_text:
			self->set_cancel_button_text(static_cast<const char*>(argument));
			self->set_cancel_tooltip(static_cast<const char*>(argument));
			break;
		}
	}
}

