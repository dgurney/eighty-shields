// The guest's INI files (conquests.ini), as Windows' profile functions read
// and write them: sections and keys compared without case, a value trimmed of
// white space and of one pair of quotes, CRLF line ends, the file made when
// the first key is written. Files are named by guest paths (code page 1252),
// which platform::vfs resolves as they are, writing through the overlay;
// Windows' rule that a bare name is in its own folder is the HLE's.
//
// get and set, which hand-written code calls, take the CPU of the calling
// guest thread as the file API does (platform/file.h): the tester defines
// them over a table of its guest memory.
#pragma once

#include "platform/context.h"

#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace platform::ini {

// A key's value, or none.
std::optional<std::string> get(rc::Cpu& c, std::string_view file, std::string_view section, std::string_view key);
// Sets a key, making its section and the file if need be; false if the file
// cannot be written.
bool set(rc::Cpu& c, std::string_view file, std::string_view section, std::string_view key, std::string_view value);

// The HLE's. The names of a file's sections, or of a section's keys, in the
// file's order.
std::vector<std::string> sections(std::string_view file);
std::vector<std::string> keys(std::string_view file, std::string_view section);
// Removes a key, or a whole section without one; false if the file cannot be
// written.
bool remove(std::string_view file, std::string_view section, std::optional<std::string_view> key);
// A value that get gives for the key of every file, whatever the file holds:
// the remaster's own settings of the game's (platform/src/config.cpp).
void answer(std::string_view section, std::string_view key, std::string value);

} // namespace platform::ini
