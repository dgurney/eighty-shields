// The engine's script parameters and substitutions.
#include "civ3/engine/snippets.h"
#include "civ3/engine/state.h"
#include "civ3/guest/bytes.h"
#include "civ3/ui/context_menu.h"
#include "civ3/ui/picker.h"

#include <charconv>
#include <cstring>
#include <string_view>

namespace {

using civ3::Bytes;
namespace parameters = civ3::snippet_state;

CIV3_GLOBAL(text_param_numbers, text_param_numbers, int32_t[parameters::number_count]);
CIV3_GLOBAL(text_param_genders, text_param_colors, uint32_t[parameters::text_count]);
CIV3_GLOBAL(text_param_plurals, text_param_plurals, uint32_t[parameters::text_count]);
CIV3_GLOBAL(text_param_choices, text_param_choices, civ3::embed<civ3::SnippetChoice>[parameters::text_count]);
CIV3_GLOBAL(saved_strings, text_param_saved_strings, char[parameters::text_count][parameters::text_size]);
CIV3_GLOBAL(saved_genders, text_param_saved_genders, uint32_t[parameters::text_count]);
// Save and restore copy all 20 numbers starting here (0x0061bb80 and 0x0061bc10).
// The last ten overlap the start of saved_links, which each routine copies later.
CIV3_GLOBAL(saved_numbers, text_param_saved_numbers, int32_t[parameters::number_count]);
CIV3_GLOBAL(saved_plurals, text_param_saved_plurals, uint32_t[parameters::text_count]);
CIV3_GLOBAL(saved_choices, text_param_saved_choices, civ3::embed<civ3::SnippetChoice>[parameters::text_count]);
CIV3_GLOBAL(saved_links, text_param_saved_links, civ3::embed<civ3::SnippetLink>[parameters::text_count]);
CIV3_GLOBAL(saved_gender, text_param_saved_gender, int32_t);
CIV3_GLOBAL(saved_plural, text_param_saved_plural, int32_t);

char byte(Bytes text) { return static_cast<char>(text.at<uint8_t>(0).get()); }

Bytes find(Bytes text, std::string_view needle) {
	const size_t offset = text.str().find(needle);
	return offset == std::string_view::npos ? Bytes(nullptr) : text + static_cast<uint32_t>(offset);
}

Bytes first_digit(Bytes text) {
	if (!text) return text;
	for (Bytes next = text; byte(next); next = next + 1)
		if (byte(next) >= '0' && byte(next) <= '9') return next;
	return Bytes(nullptr);
}

Bytes text_parameter(int32_t index) {
	return {civ3::snippet_state::entered_text()[index].ptr()};
}

void copy_text(Bytes dest, Bytes source) {
	dest.copy_forward(source, static_cast<uint32_t>(source.str().size()) + 1);
}

// strcat's inlined forward copy, including the existing terminator.
void append(Bytes dest, Bytes source) {
	copy_text(dest + static_cast<uint32_t>(dest.str().size()), source);
}

void append_host(Bytes dest, std::string_view text) {
	const Bytes end = dest + static_cast<uint32_t>(dest.str().size());
	end.copy(text.data(), text.size());
	end.at<uint8_t>(static_cast<uint32_t>(text.size())) = 0;
}

void append_number(Bytes dest, int32_t value) {
	char digits[12];
	const auto [end, error] = std::to_chars(digits, digits + sizeof digits, value);
	(void)error;
	append_host(dest, {digits, static_cast<size_t>(end - digits)});
}

void elide_french_articles(Bytes text) {
	static constexpr std::string_view articles[] = {" de ", " le ", " la ", "De ", "Le ", "La "};
	for (Bytes from = text;;) {
		Bytes earliest(nullptr), ending(nullptr);
		for (uint32_t i = 0; i != 6; ++i) {
			const Bytes at = find(from, articles[i]);
			if (at && (!earliest || at.ptr() < earliest.ptr())) {
				earliest = at;
				ending = at + (i < 3 ? 2 : 1);
			}
		}
		if (!earliest) return;
		const char next = byte(ending + 2);
		if (next && std::string_view("aeiouyhAEIOUYH").find(next) != std::string_view::npos) {
			ending.at<uint8_t>(0) = '\'';
			for (uint32_t offset = 1;; ++offset) {
				const uint8_t ch = ending.at<uint8_t>(offset + 1);
				ending.at<uint8_t>(offset) = ch;
				if (!ch) break;
			}
		}
		from = earliest + 1;
	}
}

template <class Range>
void save_range(const Range& dest, const Range& source, uint32_t size) {
	civ3::bytes_of(dest).copy_forward(civ3::bytes_of(source), size);
}

} // namespace

civ3::gaddr<const char> civ3::engine::text_first_digit(gaddr<const char> text) {
	return first_digit(Bytes(text)).ptr<const char>();
}

uint32_t civ3::engine::append_newline(gaddr<char> text) {
	const Bytes buffer(text);
	const uint32_t end = static_cast<uint32_t>(buffer.str().size());
	buffer.at<uint8_t>(end) = '\n';
	buffer.at<uint8_t>(end + 1) = 0;
	return 0;
}

uint32_t civ3::engine::text_param_int(uint32_t index, int32_t value) {
	if (index >= parameters::number_count) return 3;
	text_param_numbers()[index] = value;
	return 0;
}

uint32_t civ3::engine::text_param_string(uint32_t index, gaddr<const char> source, int32_t gender, int32_t plural) {
	if (index >= parameters::text_count || !source) return 3;
	text_param_genders()[index] = static_cast<uint32_t>(gender < 0 ? civ3::text_param_default_gender().get() : gender);
	text_param_plurals()[index] = static_cast<uint32_t>(plural < 0 ? civ3::text_param_default_plural().get() : plural);
	const Bytes dest = text_parameter(static_cast<int32_t>(index));
	dest.at<uint8_t>(0) = 0;
	copy_text(dest, Bytes(source));
	return 0;
}

uint32_t civ3::engine::text_param_link(uint32_t index, gaddr<const char> source, int32_t target) {
	if (index >= parameters::text_count || !source) return 3;
	const SnippetLink link = civ3::text_param_links()[index];
	const Bytes dest = civ3::bytes_of(link.text());
	dest.at<uint8_t>(0) = 0;
	copy_text(dest, Bytes(source));
	link.target() = target;
	return 0;
}

uint32_t civ3::engine::text_param_list(uint32_t index, gaddr<SnippetPicker> picker, int32_t target) {
	if (index >= parameters::text_count || !picker) return 3;
	const SnippetList list = civ3::text_param_lists()[index];
	list.picker().set(picker);
	list.target() = target;
	return 0;
}

int32_t civ3::engine::text_params_save() {
	const int32_t gender = civ3::text_param_default_gender();
	saved_gender() = gender;
	save_range(saved_strings(), parameters::entered_text(), parameters::text_count * parameters::text_size);
	saved_plural() = civ3::text_param_default_plural().get();
	save_range(saved_genders(), text_param_genders(), parameters::text_count * sizeof(uint32_t));
	save_range(saved_numbers(), text_param_numbers(), parameters::number_count * sizeof(int32_t));
	save_range(saved_plurals(), text_param_plurals(), parameters::text_count * sizeof(uint32_t));
	save_range(saved_choices(), text_param_choices(), parameters::text_count * sizeof(SnippetChoice::Layout));
	save_range(saved_links(), civ3::text_param_links(), parameters::text_count * sizeof(SnippetLink::Layout));
	return gender;
}

int32_t civ3::engine::text_params_restore() {
	const int32_t gender = saved_gender();
	save_range(parameters::entered_text(), saved_strings(), parameters::text_count * parameters::text_size);
	civ3::text_param_default_plural() = saved_plural().get();
	civ3::text_param_default_gender() = gender;
	save_range(text_param_genders(), saved_genders(), parameters::text_count * sizeof(uint32_t));
	save_range(text_param_numbers(), saved_numbers(), parameters::number_count * sizeof(int32_t));
	save_range(text_param_plurals(), saved_plurals(), parameters::text_count * sizeof(uint32_t));
	save_range(text_param_choices(), saved_choices(), parameters::text_count * sizeof(SnippetChoice::Layout));
	save_range(civ3::text_param_links(), saved_links(), parameters::text_count * sizeof(SnippetLink::Layout));
	return gender;
}

uint32_t civ3::engine::process_text_snippet(gaddr<const char> in, gaddr<char> out) {
	Bytes input(in), output(out);
	if (!input || !output) return 3;
	const Bytes result = output;
	// A numeric plural selector does not set gender; treat an unset first
	// gender-dependent selection as masculine.
	uint32_t gender = 0;
	const auto advance = [&](Bytes next) {
		input = next;
	};
	const auto prefix = [&](Bytes end) {
		const uint32_t length = end.ptr() - input.ptr();
		output.copy_forward(input, length);
		output = output + length;
		output.at<uint8_t>(0) = 0;
	};
	const auto finish_append = [&] { output = output + static_cast<uint32_t>(output.str().size()); };
	while (const Bytes token = find(input, "$")) {
		const char kind = byte(token + 1);
		if (kind == '$' || (kind == 'L' && token.str().starts_with("$LINK<"))) {
			prefix(token + 1);
			advance(token + (kind == '$' ? 2 : 1));
			continue;
		}
		if (kind == '<') {
			prefix(token);
			const Bytes close = find(token, ">");
			if (!close) {
				advance(token + 1);
				continue;
			}
			advance(close + 1);
			Bytes choice = token + 2;
			uint32_t plural = 0;
			while (byte(choice) == ' ') choice = choice + 1;
			const char selector = byte(choice);
			int32_t index = -1;
			if (selector == 'M' || selector == 'm') gender = 0;
			else if (selector == 'F' || selector == 'f') gender = 1;
			else if (selector == 'N' || selector == 'n') gender = 2;
			else if (selector == '#') {
				choice = choice + 1;
				index = static_cast<int8_t>(byte(choice)) - '0';
				plural = text_param_numbers()[index].get() != 1;
			} else {
				index = static_cast<int8_t>(selector) - '0';
				if (index >= static_cast<int32_t>(parameters::text_count)) continue;
				gender = text_param_genders()[index];
				plural = text_param_plurals()[index];
			}
			choice = choice + 1;
			if (index < 0 && byte(choice) >= '0' && byte(choice) <= '9') {
				plural = static_cast<int8_t>(byte(choice)) - '1';
				choice = choice + 1;
			}
			while (byte(choice) == ' ') choice = choice + 1;
			if (byte(choice) == ':') choice = choice + 1;
			uint32_t colons = 0;
			for (Bytes p = choice; p.ptr() < input.ptr(); p = p + 1) colons += byte(p) == ':';
			if (!colons) {
				if (const Bytes digit = first_digit(choice)) {
					choice = text_parameter(byte(digit) - '0');
					for (Bytes p = choice; byte(p); p = p + 1) colons += byte(p) == ':';
				}
			}
			uint32_t skip = colons;
			if (colons == 1) skip = plural != 0;
			else if (colons == 2) skip = gender;
			else if (colons == 3) skip = (gender != 0) + (plural ? 2 : 0);
			else if (colons == 5) skip = gender + (plural ? 3 : 0);
			while (skip) {
				if (byte(choice) == ':') --skip;
				choice = choice + 1;
			}
			while (byte(choice) && byte(choice) != ':' && byte(choice) != '>') {
				output.at<uint8_t>(0) = choice.at<uint8_t>(0).get();
				output = output + 1;
				choice = choice + 1;
			}
			output.at<uint8_t>(0) = 0;
			continue;
		}
		const bool number = kind == 'N' && token.str().starts_with("$NUMBER");
		const bool short_number = !number && kind == 'N' && token.str().starts_with("$NUM");
		const bool hex = kind == 'H' && token.str().starts_with("$HEX");
		if (number || short_number || hex) {
			const uint32_t offset = number ? 7 : 4;
			int32_t index = static_cast<int8_t>(byte(token + offset)) - '0';
			if (short_number && index > 9) {
				index = static_cast<int8_t>(byte(token + offset)) - '7';
				if (index < 0) return 14;
			}
			if (index >= static_cast<int32_t>(parameters::number_count)) return 14;
			prefix(token);
			advance(token + offset + 1);
			// $HEX passes radix 10 too; this is the original's spelling.
			append_number(output, text_param_numbers()[index]);
			finish_append();
			continue;
		}
		if (kind == 'L' && token.str().starts_with("$LINK")) {
			const int32_t index = static_cast<int8_t>(byte(token + 5)) - '0';
			if (index >= static_cast<int32_t>(parameters::text_count)) return 14;
			prefix(token + 5);
			advance(token + 6);
			const SnippetLink link = civ3::text_param_links()[index];
			append_host(output, "<");
			append(output, civ3::bytes_of(link.text()));
			append_host(output, "=");
			append_number(output, link.target());
			append_host(output, ">");
			finish_append();
			continue;
		}
		if (kind == 'D' && (token.str().starts_with("$DROPDOWN") ||
		                    token.str().starts_with("$DROPLINK"))) {
			const int32_t index = static_cast<int8_t>(byte(token + 9)) - '0';
			if (index >= static_cast<int32_t>(parameters::text_count)) return 14;
			const uint32_t length = token.ptr() - input.ptr();
			prefix(token);
			advance(token + 10);
			output.copy_forward(token, 10);
			output = output + 10;
			output.at<uint8_t>(0) = 0;
			gaddr<const char> chosen = 0;
			const SnippetList list = civ3::text_param_lists()[index];
			if (list.picker()) {
				const Picker picker(list.picker().get());
				chosen = ui::snippet_picker_text(picker, picker.chosen());
			} else {
				const SnippetChoice choice = text_param_choices()[index];
				const ContextMenu popup(choice.menu().get());
				const int32_t row = ui::context_menu_find(popup, choice.id());
				if (row < ContextMenu::capacity) chosen = popup.items()[row].text().get().as<const char>();
			}
			append(output, Bytes(chosen));
			// The original reuses its prefix-length local as the suffix string.
			const char suffix[] = {'~', static_cast<char>(length >> 8), static_cast<char>(length >> 16),
			                       static_cast<char>(length >> 24), 0};
			append_host(output, {suffix, std::strlen(suffix)});
			finish_append();
			continue;
		}
		const Bytes digit = first_digit(token);
		if (!digit || byte(digit) - '0' > 9) return 14;
		prefix(token);
		advance(digit + 1);
		append(output, text_parameter(byte(digit) - '0'));
		finish_append();
	}
	append(output, input);
	if (civ3::language() == 1) elide_french_articles(result);
	return 0;
}

