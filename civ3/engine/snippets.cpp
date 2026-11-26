// The engine's script parameters and substitutions.
#include "civ3/engine/native/snippets.h"
#include "civ3/guest/bytes.h"
#include "civ3/ui/context_menu.h"
#include "civ3/ui/picker.h"

#include <charconv>
#include <cstring>
#include <string_view>

namespace {

using civ3::Bytes;
namespace parameters = civ3::snippet_state;

char byte(Bytes text) { return static_cast<char>(text.at<uint8_t>(0).get()); }

Bytes find(const rc::Cpu& c, Bytes text, std::string_view needle) {
	const size_t offset = text.str().find(needle);
	return offset == std::string_view::npos ? Bytes(c, nullptr) : text + static_cast<uint32_t>(offset);
}

Bytes first_digit(const rc::Cpu& c, Bytes text) {
	if (!text) return text;
	for (Bytes next = text; byte(next); next = next + 1)
		if (byte(next) >= '0' && byte(next) <= '9') return next;
	return Bytes(c, nullptr);
}

Bytes text_parameter(const rc::Cpu& c, int32_t index) {
	return {c, parameters::strings(c)[index].ptr()};
}

void copy_text(rc::Cpu& c, Bytes dest, Bytes source) {
	dest.copy_forward(c, source, static_cast<uint32_t>(source.str().size()) + 1);
}

// strcat's inlined forward copy, including the existing terminator.
void append(rc::Cpu& c, Bytes dest, Bytes source) {
	copy_text(c, dest + static_cast<uint32_t>(dest.str().size()), source);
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

void elide_french_articles(const rc::Cpu& c, Bytes text) {
	static constexpr std::string_view articles[] = {" de ", " le ", " la ", "De ", "Le ", "La "};
	for (Bytes from = text;;) {
		Bytes earliest(c, nullptr), ending(c, nullptr);
		for (uint32_t i = 0; i != 6; ++i) {
			const Bytes at = find(c, from, articles[i]);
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
void save_range(rc::Cpu& c, const Range& dest, const Range& source, uint32_t size) {
	civ3::bytes_of(dest).copy_forward(c, civ3::bytes_of(source), size);
}

} // namespace

civ3::gaddr<const char> civ3::engine::text_first_digit(rc::Cpu& c, gaddr<const char> text) {
	return first_digit(c, Bytes(c, text)).ptr<const char>();
}

CIV3_ADAPTER(text_first_digit, civ3::engine::text_first_digit);

uint32_t civ3::engine::append_newline(rc::Cpu& c, gaddr<char> text) {
	const Bytes buffer(c, text);
	const uint32_t end = static_cast<uint32_t>(buffer.str().size());
	buffer.at<uint8_t>(end) = '\n';
	buffer.at<uint8_t>(end + 1) = 0;
	return 0;
}

CIV3_ADAPTER(append_newline, civ3::engine::append_newline);

uint32_t civ3::engine::text_param_int(rc::Cpu& c, uint32_t index, int32_t value) {
	if (index >= parameters::number_count) return 3;
	parameters::numbers(c)[index] = value;
	return 0;
}

CIV3_ADAPTER(text_param_int, civ3::engine::text_param_int);

uint32_t civ3::engine::text_param_string(rc::Cpu& c, uint32_t index, gaddr<const char> source, int32_t gender,
                                       int32_t plural) {
	if (index >= parameters::text_count || !source) return 3;
	parameters::genders(c)[index] = static_cast<uint32_t>(gender < 0 ? parameters::default_gender(c).get() : gender);
	parameters::plurals(c)[index] = static_cast<uint32_t>(plural < 0 ? parameters::default_plural(c).get() : plural);
	const Bytes dest = text_parameter(c, static_cast<int32_t>(index));
	dest.at<uint8_t>(0) = 0;
	copy_text(c, dest, Bytes(c, source));
	return 0;
}

CIV3_ADAPTER(text_param_string, civ3::engine::text_param_string);

uint32_t civ3::engine::text_param_link(rc::Cpu& c, uint32_t index, gaddr<const char> source, int32_t target) {
	if (index >= parameters::text_count || !source) return 3;
	const SnippetLink link = parameters::links(c)[index];
	const Bytes dest = civ3::bytes_of(link.text());
	dest.at<uint8_t>(0) = 0;
	copy_text(c, dest, Bytes(c, source));
	link.target() = target;
	return 0;
}

CIV3_ADAPTER(text_param_link, civ3::engine::text_param_link);

uint32_t civ3::engine::text_param_list(rc::Cpu& c, uint32_t index, gaddr<SnippetPicker> picker, int32_t target) {
	if (index >= parameters::text_count || !picker) return 3;
	const SnippetList list = parameters::lists(c)[index];
	list.picker().set(picker);
	list.target() = target;
	return 0;
}

CIV3_ADAPTER(text_param_list, civ3::engine::text_param_list);

int32_t civ3::engine::text_params_save(rc::Cpu& c) {
	const int32_t gender = parameters::default_gender(c);
	parameters::saved_gender(c) = gender;
	save_range(c, parameters::saved_strings(c), parameters::strings(c), parameters::text_count * parameters::text_size);
	parameters::saved_plural(c) = parameters::default_plural(c).get();
	save_range(c, parameters::saved_genders(c), parameters::genders(c), parameters::text_count * sizeof(uint32_t));
	save_range(c, parameters::saved_numbers(c), parameters::numbers(c), parameters::number_count * sizeof(int32_t));
	save_range(c, parameters::saved_plurals(c), parameters::plurals(c), parameters::text_count * sizeof(uint32_t));
	save_range(c, parameters::saved_choices(c), parameters::choices(c), parameters::text_count * sizeof(SnippetChoice::Layout));
	save_range(c, parameters::saved_links(c), parameters::links(c), parameters::text_count * sizeof(SnippetLink::Layout));
	return gender;
}

CIV3_ADAPTER(text_params_save, civ3::engine::text_params_save);

int32_t civ3::engine::text_params_restore(rc::Cpu& c) {
	const int32_t gender = parameters::saved_gender(c);
	save_range(c, parameters::strings(c), parameters::saved_strings(c), parameters::text_count * parameters::text_size);
	parameters::default_plural(c) = parameters::saved_plural(c).get();
	parameters::default_gender(c) = gender;
	save_range(c, parameters::genders(c), parameters::saved_genders(c), parameters::text_count * sizeof(uint32_t));
	save_range(c, parameters::numbers(c), parameters::saved_numbers(c), parameters::number_count * sizeof(int32_t));
	save_range(c, parameters::plurals(c), parameters::saved_plurals(c), parameters::text_count * sizeof(uint32_t));
	save_range(c, parameters::choices(c), parameters::saved_choices(c), parameters::text_count * sizeof(SnippetChoice::Layout));
	save_range(c, parameters::links(c), parameters::saved_links(c), parameters::text_count * sizeof(SnippetLink::Layout));
	return gender;
}

CIV3_ADAPTER(text_params_restore, civ3::engine::text_params_restore);

uint32_t civ3::engine::process_text_snippet(rc::Cpu& c, gaddr<const char> in, gaddr<char> out) {
	Bytes input(c, in), output(c, out);
	if (!input || !output) return 3;
	const Bytes result = output;
	const Frame frame(c);
	// A numeric plural selector does not set gender. Treat its unset first
	// gender-dependent selection as masculine (docs/re/departures.md).
	uint32_t gender = 0;
	const auto advance = [&](Bytes next) {
		input = next;
		frame.arg<gaddr<const char>>(0).set(next.ptr<const char>());
	};
	const auto prefix = [&](Bytes end) {
		const uint32_t length = end.ptr() - input.ptr();
		output.copy_forward(c, input, length);
		output = output + length;
		output.at<uint8_t>(0) = 0;
	};
	const auto finish_append = [&] { output = output + static_cast<uint32_t>(output.str().size()); };
	while (const Bytes token = find(c, input, "$")) {
		const char kind = byte(token + 1);
		if (kind == '$' || (kind == 'L' && token.str().starts_with("$LINK<"))) {
			prefix(token + 1);
			advance(token + (kind == '$' ? 2 : 1));
			continue;
		}
		if (kind == '<') {
			prefix(token);
			const Bytes close = find(c, token, ">");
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
				plural = parameters::numbers(c)[index].get() != 1;
			} else {
				index = static_cast<int8_t>(selector) - '0';
				if (index >= static_cast<int32_t>(parameters::text_count)) continue;
				gender = parameters::genders(c)[index];
				plural = parameters::plurals(c)[index];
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
				if (const Bytes digit = first_digit(c, choice)) {
					choice = text_parameter(c, byte(digit) - '0');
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
			append_number(output, parameters::numbers(c)[index]);
			finish_append();
			continue;
		}
		if (kind == 'L' && token.str().starts_with("$LINK")) {
			const int32_t index = static_cast<int8_t>(byte(token + 5)) - '0';
			if (index >= static_cast<int32_t>(parameters::text_count)) return 14;
			prefix(token + 5);
			advance(token + 6);
			const SnippetLink link = parameters::links(c)[index];
			append_host(output, "<");
			append(c, output, civ3::bytes_of(link.text()));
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
			output.copy_forward(c, token, 10);
			output = output + 10;
			output.at<uint8_t>(0) = 0;
			gaddr<const char> chosen = 0;
			const SnippetList list = parameters::lists(c)[index];
			if (list.picker()) {
				const Picker picker(c, list.picker().get());
				chosen = direct<ui::snippet_picker_text>(c, picker, picker.chosen());
			} else {
				const SnippetChoice choice = parameters::choices(c)[index];
				const ContextMenu popup(c, choice.menu().get());
				const int32_t row = direct<ui::context_menu_find>(c, popup, choice.id());
				if (row < ContextMenu::capacity) chosen = popup.items()[row].text().get().as<const char>();
			}
			append(c, output, Bytes(c, chosen));
			// The original reuses its prefix-length local as the suffix string.
			const char suffix[] = {'~', static_cast<char>(length >> 8), static_cast<char>(length >> 16),
			                       static_cast<char>(length >> 24), 0};
			append_host(output, {suffix, std::strlen(suffix)});
			finish_append();
			continue;
		}
		const Bytes digit = first_digit(c, token);
		if (!digit || byte(digit) - '0' > 9) return 14;
		prefix(token);
		advance(digit + 1);
		append(c, output, text_parameter(c, byte(digit) - '0'));
		finish_append();
	}
	append(c, output, input);
	if (parameters::language(c) == 1) elide_french_articles(c, result);
	return 0;
}

CIV3_ADAPTER(process_text_snippet, civ3::engine::process_text_snippet);
