// The game's debug remark groups and their original variadic call sites.
#pragma once

#include "civ3/game/image_strings.h"
#include "civ3/guest/code.h"
#include "civ3/guest/format_arguments.h"
#include "civ3/guest/override.h"

namespace civ3::game {

using RemarkOutput = Code<uint32_t(gaddr<const char>, int32_t)>;

CIV3_GLOBAL_INIT(remarks_on, remarks_on, uint32_t, 1);
CIV3_GLOBAL(remark_levels, remark_groups_enabled, uint64_t);
CIV3_GLOBAL_INIT(remark_group_count, remark_group_count, uint32_t, 1);
CIV3_GLOBAL_INIT(remark_group_names, remark_group_names, gaddr<const char>[32],
                 {image_strings::str_remark_group_main_text.ptr()});

uint32_t remark_output_debug_string(rc::Cpu& c, gaddr<const char> text);
void remark_parse_command_line(rc::Cpu& c, gaddr<const char> line);

} // namespace civ3::game

CIV3_NATIVE(cdecl, civ3::game::remark_output_debug_string, remark_output_debug_string);
CIV3_NATIVE(cdecl, civ3::game::remark_parse_command_line, remark_parse_command_line);

namespace civ3::game {

uint32_t print_group(rc::Cpu& c, uint32_t depth, gaddr<const char> group, int32_t level,
                     gaddr<const char> format, crt::FormatArguments args);

template <class... Args>
uint32_t print_remark_at(rc::Cpu& c, uint32_t depth, gaddr<const char> group, int32_t level,
                         gaddr<const char> format, Args... args) {
	const std::array<crt::FormatArgument, sizeof...(Args)> words{crt::format_argument(c, args)...};
	return print_group(c, depth, group, level, format, crt::FormatArguments(words));
}

template <class... Args>
uint32_t print_main_remark_at(rc::Cpu& c, uint32_t depth, int32_t level, gaddr<const char> format, Args... args) {
	if (!remarks_on(c) || (level && !remark_levels(c))) return 0;
	return print_remark_at(c, depth, image_strings::remark_group_main(c).get(), level, format, args...);
}

} // namespace civ3::game
