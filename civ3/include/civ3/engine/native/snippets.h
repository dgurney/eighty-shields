#pragma once

#include "civ3/engine/snippets.h"
#include "civ3/guest/native.h"

namespace civ3::engine {

gaddr<const char> text_first_digit(rc::Cpu& c, gaddr<const char> text);
uint32_t append_newline(rc::Cpu& c, gaddr<char> text);
uint32_t text_param_int(rc::Cpu& c, uint32_t index, int32_t value);
uint32_t text_param_string(rc::Cpu& c, uint32_t index, gaddr<const char> source, int32_t gender, int32_t plural);
uint32_t text_param_link(rc::Cpu& c, uint32_t index, gaddr<const char> source, int32_t target);
uint32_t text_param_list(rc::Cpu& c, uint32_t index, gaddr<SnippetPicker> list, int32_t target);
int32_t text_params_save(rc::Cpu& c);
int32_t text_params_restore(rc::Cpu& c);
uint32_t process_text_snippet(rc::Cpu& c, gaddr<const char> input, gaddr<char> output);

} // namespace civ3::engine

CIV3_NATIVE(cdecl, civ3::engine::text_first_digit, text_first_digit);
CIV3_NATIVE(cdecl, civ3::engine::append_newline, append_newline);
CIV3_NATIVE(cdecl, civ3::engine::text_param_int, text_param_int);
CIV3_NATIVE(cdecl, civ3::engine::text_param_string, text_param_string);
CIV3_NATIVE(cdecl, civ3::engine::text_param_link, text_param_link);
CIV3_NATIVE(cdecl, civ3::engine::text_param_list, text_param_list);
CIV3_NATIVE(cdecl, civ3::engine::text_params_save, text_params_save);
CIV3_NATIVE(cdecl, civ3::engine::text_params_restore, text_params_restore);
CIV3_NATIVE(cdecl, civ3::engine::process_text_snippet, process_text_snippet);
