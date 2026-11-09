// The tester's definition of the platform's file dialogs (platform/dialog.h):
// the answer of the state (tools/tester/crates/gen-files/src/file_dialog.rs), as the tester's stubs of
// GetSaveFileNameA and GetOpenFileNameA give it.

#include "platform/dialog.h"
#include "tester_files.h"

#include <cstring>

namespace platform::dialog {

std::optional<std::string> choose(rc::Cpu& c, const Request&) {
	const uint32_t answer = rc::rd32(c.mem, tester_files::DIALOG_ANSWER);
	if (!answer) return std::nullopt;
	return std::string(reinterpret_cast<const char*>(c.mem + answer));
}

void answer(std::optional<std::string>) {}

} // namespace platform::dialog
