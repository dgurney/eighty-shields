#pragma once

#include "civ3/game/image_strings.h"
#include "civ3/guest/code.h"
#include "civ3/guest/format_arguments.h"
#include "civ3/guest/override.h"

// The game's debug remark groups and their original variadic call sites.
namespace civ3::game {

using RemarkOutput = Code<uint32_t(gaddr<const char>, int32_t)>;

// GetCommandLineA's line, which the remarks' and WinMain's switches are read
// from: the remaster starts the game without one, so it is empty.
gaddr<const char> command_line();

uint32_t remark_output_debug_string(gaddr<const char> text);
void remark_parse_command_line(gaddr<const char> line);

} // namespace civ3::game

namespace civ3::game {

uint32_t print_group(gaddr<const char> group, int32_t level, gaddr<const char> format, crt::FormatArguments args);

template <class... Args>
uint32_t print_remark(gaddr<const char> group, int32_t level, gaddr<const char> format, Args... args) {
	const std::array<crt::FormatArgument, sizeof...(Args)> words{crt::format_argument(args)...};
	return print_group(group, level, format, crt::FormatArguments(words));
}

} // namespace civ3::game
