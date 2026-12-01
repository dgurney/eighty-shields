#pragma once

#include "civ3/game/image_strings.h"
#include "civ3/crt/format_arguments.h"
#include "civ3/exe_names.h"

namespace civ3 { struct GameState; }

// The game's debug remark groups and their original variadic call sites.
namespace civ3::game {

using RemarkOutput = uint32_t (*)(const char*, int32_t);

// GetCommandLineA's line, which the remarks' and WinMain's switches are read
// from: the remaster starts the game without one, so it is empty.
const char* command_line();

// The remarks' output, which takes the text of the two words its callers
// pass.
uint32_t remark_output_debug_string(const char* text, int32_t);
void remark_parse_command_line(GameState&, const char* line);

} // namespace civ3::game

namespace civ3::game {

uint32_t print_group(GameState&, const char* group, int32_t level, const char* format, crt::FormatArguments args);

template <class... Args>
uint32_t print_remark(GameState& rules_state, const char* group, int32_t level, const char* format, Args... args) {
	const std::array<crt::FormatArgument, sizeof...(Args)> words{crt::format_argument(args)...};
	return print_group(rules_state, group, level, format, crt::FormatArguments(words));
}

} // namespace civ3::game
