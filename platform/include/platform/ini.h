// The game's INI files (conquests.ini), as Windows' profile functions read
// and write them: sections and keys compared without case, a value trimmed of
// white space and of one pair of quotes, CRLF line ends, the file made when
// the first key is written. Files are named by the game's paths (code page
// 1252), which platform::vfs resolves as they are, writing through the
// overlay.
#pragma once

#include <optional>
#include <string>
#include <string_view>

namespace platform::ini {

// A key's value, or none.
std::optional<std::string> get(std::string_view file, std::string_view section, std::string_view key);
// Sets a key, making its section and the file if need be; false if the file
// cannot be written.
bool set(std::string_view file, std::string_view section, std::string_view key, std::string_view value);

// A value that get gives for the key of every file, whatever the file holds:
// the remaster's own settings of the game's (platform/src/io/config.cpp).
void answer(std::string_view section, std::string_view key, std::string value);

} // namespace platform::ini
