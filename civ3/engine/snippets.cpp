// The engine's script parameters and substitutions.
#include "civ3/engine/snippets.h"
#include "civ3/engine/native/snippets.h"
#include "civ3/guest/override.h"

#include <charconv>
#include <cstring>
#include <string_view>

CIV3_HAND_WRITTEN(context_menu_find);
CIV3_HAND_WRITTEN(snippet_picker_text);

namespace {

namespace g = civ3::globals;
using civ3::ptr;

uint32_t rd32(const rc::Cpu& c, uint32_t p) { return rc::rd32(c.mem, p); }
void wr32(rc::Cpu& c, uint32_t p, uint32_t v) { rc::wr32(c.mem, p, v); }
char byte(const rc::Cpu& c, uint32_t p) { return static_cast<char>(rc::rd8(c.mem, p)); }

uint32_t find(const rc::Cpu& c, uint32_t p, const char* needle) {
	const char* found = std::strstr(ptr(c, p), needle);
	return found ? civ3::addr(c, found) : 0;
}

uint32_t first_digit(const rc::Cpu& c, uint32_t p) {
	if (!p) return 0;
	for (; byte(c, p); ++p)
		if (byte(c, p) >= '0' && byte(c, p) <= '9') return p;
	return 0;
}

uint32_t text_parameter(int32_t index) { return g::entered_text + static_cast<uint32_t>(index) * 0x1000; }

void copy_text(rc::Cpu& c, uint32_t dst, uint32_t src) {
	civ3::copy_forward(c, dst, src, static_cast<uint32_t>(std::strlen(ptr(c, src))) + 1);
}

// strcat's inlined forward copy, including the existing terminator.
void append(rc::Cpu& c, uint32_t dst, uint32_t src) {
	copy_text(c, dst + static_cast<uint32_t>(std::strlen(ptr(c, dst))), src);
}

void append_host(rc::Cpu& c, uint32_t dst, std::string_view text) {
	const uint32_t end = dst + static_cast<uint32_t>(std::strlen(ptr(c, dst)));
	civ3::guest_copy(c, end, text.data(), text.size());
	rc::wr8(c.mem, end + static_cast<uint32_t>(text.size()), 0);
}

void append_number(rc::Cpu& c, uint32_t dst, int32_t value) {
	char digits[12];
	const auto [end, error] = std::to_chars(digits, digits + sizeof digits, value);
	(void)error;
	append_host(c, dst, {digits, static_cast<size_t>(end - digits)});
}

void elide_french_articles(rc::Cpu& c, uint32_t text) {
	static constexpr const char* articles[] = {" de ", " le ", " la ", "De ", "Le ", "La "};
	for (uint32_t from = text;;) {
		uint32_t earliest = 0, ending = 0;
		for (uint32_t i = 0; i != 6; ++i) {
			const uint32_t at = find(c, from, articles[i]);
			if (at && (!earliest || at < earliest)) {
				earliest = at;
				ending = at + (i < 3 ? 2 : 1);
			}
		}
		if (!earliest) return;
		if (std::strchr("aeiouyhAEIOUYH", byte(c, ending + 2)) && byte(c, ending + 2)) {
			rc::wr8(c.mem, ending, '\'');
			for (uint32_t p = ending + 1;; ++p) {
				const uint8_t ch = rc::rd8(c.mem, p + 1);
				rc::wr8(c.mem, p, ch);
				if (!ch) break;
			}
		}
		from = earliest + 1;
	}
}

} // namespace

CIV3_CDECL(text_first_digit) { return first_digit(c, A(0)); }

CIV3_CDECL(append_newline) {
	const uint32_t end = A(0) + static_cast<uint32_t>(std::strlen(ptr(c, A(0))));
	rc::wr8(c.mem, end, '\n');
	rc::wr8(c.mem, end + 1, 0);
	return 0;
}

uint32_t civ3::engine::text_param_int(rc::Cpu& c, uint32_t index, int32_t value) {
	if (index >= 20) return 3;
	wr32(c, g::text_param_numbers + index * 4, static_cast<uint32_t>(value));
	return 0;
}

CIV3_ADAPTER(text_param_int, civ3::engine::text_param_int);

uint32_t civ3::engine::text_param_string(rc::Cpu& c, uint32_t index, gaddr<const char> source, int32_t gender, int32_t plural) {
	if (index >= 10 || !source.addr) return 3;
	wr32(c, g::text_param_colors + index * 4, gender < 0 ? rd32(c, g::text_param_default_gender) : static_cast<uint32_t>(gender));
	wr32(c, g::text_param_plurals + index * 4, plural < 0 ? rd32(c, g::text_param_default_plural) : static_cast<uint32_t>(plural));
	const uint32_t dest = text_parameter(static_cast<int32_t>(index));
	rc::wr8(c.mem, dest, 0);
	copy_text(c, dest, source.addr);
	return 0;
}

CIV3_ADAPTER(text_param_string, civ3::engine::text_param_string);

CIV3_CDECL(text_param_link) {
	const uint32_t index = A(0), source = A(1);
	if (index >= 10 || !source) return 3;
	const civ3::SnippetLink link(c, g::text_param_links + index * sizeof(civ3::SnippetLinkLayout));
	rc::wr8(c.mem, link.addr, 0);
	copy_text(c, link.addr, source);
	link.target() = static_cast<int32_t>(A(2));
	return 0;
}

CIV3_CDECL(text_param_list) {
	const uint32_t index = A(0), list = A(1);
	if (index >= 10 || !list) return 3;
	wr32(c, g::text_param_lists + index * 8, list);
	wr32(c, g::text_param_lists + index * 8 + 4, A(2));
	return 0;
}

CIV3_CDECL(text_params_save) {
	const uint32_t gender = rd32(c, g::text_param_default_gender);
	wr32(c, g::text_param_saved_gender, gender);
	civ3::copy_forward(c, g::text_param_saved_strings, g::entered_text, 0xa000);
	wr32(c, g::text_param_saved_plural, rd32(c, g::text_param_default_plural));
	civ3::copy_forward(c, g::text_param_saved_genders, g::text_param_colors, 0x28);
	civ3::copy_forward(c, g::text_param_saved_numbers, g::text_param_numbers, 0x50);
	civ3::copy_forward(c, g::text_param_saved_plurals, g::text_param_plurals, 0x28);
	civ3::copy_forward(c, g::text_param_saved_choices, g::text_param_choices, 0x50);
	civ3::copy_forward(c, g::text_param_saved_links, g::text_param_links, 0xa50);
	return gender;
}

CIV3_CDECL(text_params_restore) {
	const uint32_t gender = rd32(c, g::text_param_saved_gender);
	civ3::copy_forward(c, g::entered_text, g::text_param_saved_strings, 0xa000);
	wr32(c, g::text_param_default_plural, rd32(c, g::text_param_saved_plural));
	wr32(c, g::text_param_default_gender, gender);
	civ3::copy_forward(c, g::text_param_colors, g::text_param_saved_genders, 0x28);
	civ3::copy_forward(c, g::text_param_numbers, g::text_param_saved_numbers, 0x50);
	civ3::copy_forward(c, g::text_param_plurals, g::text_param_saved_plurals, 0x28);
	civ3::copy_forward(c, g::text_param_choices, g::text_param_saved_choices, 0x50);
	civ3::copy_forward(c, g::text_param_links, g::text_param_saved_links, 0xa50);
	return gender;
}

CIV3_CDECL(process_text_snippet) {
	uint32_t input = A(0), output = A(1);
	if (!input || !output) return 3;
	const uint32_t result = output;
	// A numeric plural selector does not set gender. Treat its unset first
	// gender-dependent selection as masculine (docs/re/departures.md).
	uint32_t gender = 0;
	const auto advance = [&](uint32_t next) {
		input = next;
		wr32(c, c.esp + 4, next);
	};
	const auto prefix = [&](uint32_t end) {
		const uint32_t length = end - input;
		civ3::copy_forward(c, output, input, length);
		output += length;
		rc::wr8(c.mem, output, 0);
	};
	const auto finish_append = [&] { output += static_cast<uint32_t>(std::strlen(ptr(c, output))); };
	while (const uint32_t token = find(c, input, "$")) {
		const char kind = byte(c, token + 1);
		if (kind == '$' || (kind == 'L' && std::strncmp(ptr(c, token), "$LINK<", 6) == 0)) {
			prefix(token + 1);
			advance(token + (kind == '$' ? 2 : 1));
			continue;
		}
		if (kind == '<') {
			prefix(token);
			const uint32_t close = find(c, token, ">");
			if (!close) {
				advance(token + 1);
				continue;
			}
			advance(close + 1);
			uint32_t choice = token + 2, plural = 0;
			while (byte(c, choice) == ' ') ++choice;
			const char selector = byte(c, choice);
			int32_t index = -1;
			if (selector == 'M' || selector == 'm') gender = 0;
			else if (selector == 'F' || selector == 'f') gender = 1;
			else if (selector == 'N' || selector == 'n') gender = 2;
			else if (selector == '#') {
				index = static_cast<int8_t>(byte(c, ++choice)) - '0';
				plural = rd32(c, g::text_param_numbers + static_cast<uint32_t>(index) * 4) != 1;
			} else {
				index = static_cast<int8_t>(selector) - '0';
				if (index >= 10) continue;
				gender = rd32(c, g::text_param_colors + static_cast<uint32_t>(index) * 4);
				plural = rd32(c, g::text_param_plurals + static_cast<uint32_t>(index) * 4);
			}
			++choice;
			if (index < 0 && byte(c, choice) >= '0' && byte(c, choice) <= '9')
				plural = static_cast<int8_t>(byte(c, choice++)) - '1';
			while (byte(c, choice) == ' ') ++choice;
			if (byte(c, choice) == ':') ++choice;
			uint32_t colons = 0;
			for (uint32_t p = choice; p < input; ++p) colons += byte(c, p) == ':';
			if (!colons) {
				if (const uint32_t digit = first_digit(c, choice)) {
					choice = text_parameter(byte(c, digit) - '0');
					for (uint32_t p = choice; byte(c, p); ++p) colons += byte(c, p) == ':';
				}
			}
			uint32_t skip = colons;
			if (colons == 1) skip = plural != 0;
			else if (colons == 2) skip = gender;
			else if (colons == 3) skip = (gender != 0) + (plural ? 2 : 0);
			else if (colons == 5) skip = gender + (plural ? 3 : 0);
			while (skip) if (byte(c, choice++) == ':') --skip;
			while (byte(c, choice) && byte(c, choice) != ':' && byte(c, choice) != '>')
				rc::wr8(c.mem, output++, static_cast<uint8_t>(byte(c, choice++)));
			rc::wr8(c.mem, output, 0);
			continue;
		}
		const bool number = kind == 'N' && std::strncmp(ptr(c, token), "$NUMBER", 7) == 0;
		const bool short_number = !number && kind == 'N' && std::strncmp(ptr(c, token), "$NUM", 4) == 0;
		const bool hex = kind == 'H' && std::strncmp(ptr(c, token), "$HEX", 4) == 0;
		if (number || short_number || hex) {
			const uint32_t offset = number ? 7 : 4;
			int32_t index = static_cast<int8_t>(byte(c, token + offset)) - '0';
			if (short_number && index > 9) {
				index = static_cast<int8_t>(byte(c, token + offset)) - '7';
				if (index < 0) return 14;
			}
			if (index > 19) return 14;
			prefix(token);
			advance(token + offset + 1);
			// $HEX passes radix 10 too; this is the original's spelling.
			append_number(c, output, static_cast<int32_t>(rd32(c, g::text_param_numbers + index * 4)));
			finish_append();
			continue;
		}
		if (kind == 'L' && std::strncmp(ptr(c, token), "$LINK", 5) == 0) {
			const int32_t index = static_cast<int8_t>(byte(c, token + 5)) - '0';
			if (index >= 10) return 14;
			prefix(token + 5);
			advance(token + 6);
			const civ3::SnippetLink link(c, g::text_param_links + static_cast<uint32_t>(index) * sizeof(civ3::SnippetLinkLayout));
			append_host(c, output, "<");
			append(c, output, link.addr);
			append_host(c, output, "=");
			append_number(c, output, link.target());
			append_host(c, output, ">");
			finish_append();
			continue;
		}
		if (kind == 'D' && (std::strncmp(ptr(c, token), "$DROPDOWN", 9) == 0 ||
		                    std::strncmp(ptr(c, token), "$DROPLINK", 9) == 0)) {
			const int32_t index = static_cast<int8_t>(byte(c, token + 9)) - '0';
			if (index >= 10) return 14;
			const uint32_t length = token - input;
			prefix(token);
			advance(token + 10);
			civ3::copy_forward(c, output, token, 10);
			output += 10;
			rc::wr8(c.mem, output, 0);
			uint32_t chosen = 0;
			if (const uint32_t picker = rd32(c, g::text_param_lists + static_cast<uint32_t>(index) * 8)) {
				chosen = civ3::call_method(c, civ3_snippet_picker_text, picker,
				                           {static_cast<uint32_t>(civ3::SnippetPicker(c, picker).selected().get())});
			} else {
				const uint32_t popup = rd32(c, g::text_param_choices + static_cast<uint32_t>(index) * 8);
				const int32_t row = static_cast<int32_t>(civ3::call_method(c, civ3_context_menu_find, popup,
				    {rd32(c, g::text_param_choices + static_cast<uint32_t>(index) * 8 + 4)}));
				if (row < 0x100) chosen = civ3::SnippetPopupRow(c, popup + static_cast<uint32_t>(row) * 0x1c).text();
			}
			append(c, output, chosen);
			// The original reuses its prefix-length local as the suffix string.
			const char suffix[] = {'~', static_cast<char>(length >> 8), static_cast<char>(length >> 16),
			                       static_cast<char>(length >> 24), 0};
			append_host(c, output, {suffix, std::strlen(suffix)});
			finish_append();
			continue;
		}
		const uint32_t digit = first_digit(c, token);
		if (!digit || byte(c, digit) - '0' > 9) return 14;
		prefix(token);
		advance(digit + 1);
		append(c, output, text_parameter(byte(c, digit) - '0'));
		finish_append();
	}
	append(c, output, input);
	if (rd32(c, g::language) == 1) elide_french_articles(c, result);
	return 0;
}
