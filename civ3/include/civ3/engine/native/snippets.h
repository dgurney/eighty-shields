#pragma once

#include "civ3/engine/snippets.h"
#include "civ3/guest/native.h"

namespace civ3::engine {

gaddr<const char> text_first_digit(gaddr<const char> text);
uint32_t append_newline(gaddr<char> text);
uint32_t text_param_int(uint32_t index, int32_t value);
uint32_t text_param_string(uint32_t index, gaddr<const char> source, int32_t gender, int32_t plural);
uint32_t text_param_link(uint32_t index, gaddr<const char> source, int32_t target);
uint32_t text_param_list(uint32_t index, gaddr<SnippetPicker> list, int32_t target);
int32_t text_params_save();
int32_t text_params_restore();
uint32_t process_text_snippet(gaddr<const char> input, gaddr<char> output);

} // namespace civ3::engine

