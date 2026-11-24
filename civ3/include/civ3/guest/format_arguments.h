// Frame arguments of the original variadic entries that still accept
// dynamic, MSVC 6 format strings.
#pragma once

#include "civ3/guest/frame.h"

namespace civ3::crt {

class FormatArguments {
public:
	FormatArguments(const Frame& frame, uint32_t first) : words_(frame.arg<uint32_t>(first).ptr().as<const void>()) {}
	gaddr<const void> words() const { return words_; }

private:
	gaddr<const void> words_;
};

uint32_t format_list(rc::Cpu& c, uint32_t depth, gaddr<char> buffer, uint32_t count,
                     gaddr<const char> format, FormatArguments args);

} // namespace civ3::crt
