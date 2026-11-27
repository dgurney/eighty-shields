// The host's file dialogs, which the game's Save and Load screens show in the
// place of Windows' common dialogs where conquests.ini has WindowsFileBox. A
// dialog may choose a file anywhere the guest can
// name (platform/vfs.h), and blocks until the player has chosen.
//
// Hand-written code calls it with the CPU of the calling guest thread, as it
// does the file API: the tester (tools/tester/platform/) has definitions of its
// own, which answer as its stubs of Windows' dialogs do.
#pragma once

#include <cstdint>

#include "platform/context.h"

#include <optional>
#include <string>
#include <vector>

namespace platform::dialog {

enum class Kind {
	save, // asks before it replaces a file that is there
	open, // only a file that is there
};

// One of the dialog's filters, as Windows' have them: a description, and its
// patterns ("*.SAV", or several with ';' between them).
struct Filter {
	std::string description;
	std::string patterns;
};

struct Request {
	Kind kind;
	std::vector<Filter> filters;
	// The file selected at first, a guest path or a name in `folder`, or
	// none; and the folder, a guest path, or none for the current one.
	std::string file;
	std::string folder;
	// What a chosen name without an extension is given (without its dot).
	std::string extension;
};

// The guest path of the file the player chose, or none where they cancelled.
// A file the guest cannot name (a character that code page 1252 lacks, or a
// path of MAX_PATH bytes or more) is refused with a message, and the dialog
// shown again.
std::optional<std::string> choose(rc::Cpu& c, const Request& request);

// For scripted sessions: what the next dialog answers in the place of the
// player, a host path (UTF-8), or none to cancel. Answers are taken in the
// order given; without one, the host's dialog is shown, or, without a display
// to show it on, the dialog is cancelled.
void answer(std::optional<std::string> host_path);

// Shows a message with the original button choices and returned button id.
uint32_t message(rc::Cpu& c, uint32_t owner, const char* text, const char* caption, uint32_t style);

// Plays a system alert sound (MessageBeep's).
bool beep(rc::Cpu& c, uint32_t kind);

} // namespace platform::dialog
