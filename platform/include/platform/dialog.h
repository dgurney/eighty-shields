// The host's file dialogs, which the game's Save and Load screens show in the
// place of Windows' common dialogs where conquests.ini has WindowsFileBox, and
// its message boxes. A file dialog may choose a file anywhere the game can
// name (platform/vfs.h), and blocks until the player has chosen.
#pragma once

#include <cstdint>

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

// Whether the host has file dialogs; without them (iOS) choose always cancels.
bool has_file_box();

// The guest path of the file the player chose, or none where they cancelled.
// A file the guest cannot name (a character that code page 1252 lacks, or a
// path of MAX_PATH bytes or more) is refused with a message, and the dialog
// shown again.
std::optional<std::string> choose(const Request& request);

// For scripted sessions: what the next dialog answers in the place of the
// player, a host path (UTF-8), or none to cancel. Answers are taken in the
// order given; without one, the host's dialog is shown, or, without a display
// to show it on, the dialog is cancelled.
void answer(std::optional<std::string> host_path);

// A message box's buttons, the first of them the default, and its icon.
enum class Buttons : uint8_t { ok, abort_retry_ignore };
enum class Icon : uint8_t { information, error, warning };
// The button chosen, by the id the original's MessageBoxA answers with, as
// game code passes it on.
enum class Response : uint32_t { ok = 1, abort = 3, retry = 4, ignore = 5 };

// Shows the message and waits for a button; Escape chooses the default.
Response message(const char* text, const char* caption, Buttons buttons = Buttons::ok, Icon icon = Icon::information);

} // namespace platform::dialog
