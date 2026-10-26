// The engine's Windows file box (civ3/include/civ3/engine/file_dialog.h).
//
// The originals fill an OPENFILENAMEA and call GetSaveFileNameA or
// GetOpenFileNameA, the save dialog's flags OFN_OVERWRITEPROMPT |
// OFN_HIDEREADONLY | OFN_NOCHANGEDIR, the load dialog's OFN_PATHMUSTEXIST |
// OFN_FILEMUSTEXIST too. The host's dialogs (platform/dialog.h) ask before
// they replace a file, and choose only files that are there, as those flags
// ask; the current directory is left alone either way. A dialog may choose a
// file anywhere the guest can name, and gives it as a path of at most
// MAX_PATH bytes with its NUL, as the 260 bytes of `file` hold.

#include "civ3/engine/file_dialog.h"

#include "civ3/override.h"
#include "platform/dialog.h"

#include <cstring>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace {

namespace dialog = platform::dialog;
using civ3::FileDialog;
using civ3::gaddr;

// strcpy's: the bytes and the NUL.
void put(rc::Cpu& c, uint32_t to, std::string_view s) {
	std::memcpy(civ3::ptr(c, to), s.data(), s.size());
	rc::wr8(c.mem, to + static_cast<uint32_t>(s.size()), 0);
	RC_AUDIT_WRITE(to, static_cast<uint32_t>(s.size() + 1));
}

// The filter's pairs, up to the empty string after them.
std::vector<dialog::Filter> filters(const rc::Cpu& c, const FileDialog& d) {
	std::vector<dialog::Filter> out;
	uint32_t at = d.filter().addr;
	const uint32_t end = at + sizeof(civ3::FileDialogLayout::filter);
	auto next = [&]() -> std::string {
		std::string s;
		while (at < end && rc::rd8(c.mem, at)) s += static_cast<char>(rc::rd8(c.mem, at++));
		++at;
		return s;
	};
	while (at < end) {
		std::string description = next();
		if (description.empty()) break;
		out.push_back({description, next()});
	}
	return out;
}

gaddr<char> choose(rc::Cpu& c, FileDialog d, dialog::Kind kind, bool name) {
	// A name to start at is the file's too.
	if (!d.title().get().empty()) put(c, d.file().addr, d.title().get());
	const std::optional<std::string> chosen =
		dialog::choose(c, {kind, filters(c, d), std::string(d.file().get()), std::string(d.folder().get()),
		                   std::string(d.extension().get())});
	if (!chosen) return gaddr<char>(0u);
	put(c, d.file().addr, *chosen);
	const size_t slash = chosen->rfind('\\');
	put(c, d.title().addr, slash == std::string::npos ? *chosen : chosen->substr(slash + 1));
	return gaddr<char>(name ? d.title().addr : d.file().addr);
}

} // namespace

gaddr<char> civ3::file_dialog::save(rc::Cpu& c, FileDialog dialog, bool name, uint32_t) {
	return choose(c, dialog, dialog::Kind::save, name);
}

gaddr<char> civ3::file_dialog::open(rc::Cpu& c, FileDialog dialog, bool name, uint32_t) {
	return choose(c, dialog, dialog::Kind::open, name);
}

CIV3_ADAPTER(file_dialog_save, civ3::file_dialog::save);
CIV3_ADAPTER(file_dialog_open, civ3::file_dialog::open);
