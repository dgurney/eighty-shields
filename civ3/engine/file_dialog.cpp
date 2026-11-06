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

#include "civ3/crt/runtime.h"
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
	// Up to the extension, as the pair that fills the filter leaves its
	// last NUL in `filter_end`.
	uint32_t at = d.filter().addr;
	const uint32_t end = d.extension().addr;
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

namespace {

uint32_t length(const rc::Cpu& c, uint32_t s) { return static_cast<uint32_t>(std::strlen(civ3::ptr(c, s))); }

// strcat as the compiler inlines it: the source's bytes and its NUL copied to
// the end of the string at `to`, a dword at a time, then the bytes left.
void append(rc::Cpu& c, uint32_t to, uint32_t s) { civ3::copy_forward(c, to + length(c, to), s, length(c, s) + 1); }

// `field` cleared and `s` appended to it, where it is at most `max` bytes.
int32_t set(rc::Cpu& c, uint32_t field, gaddr<const char> s, uint32_t max) {
	if (!s.addr) {
		rc::wr8(c.mem, field, 0);
		return 0;
	}
	if (length(c, s.addr) > max) return 3;
	rc::wr8(c.mem, field, 0);
	append(c, field, s.addr);
	return 0;
}

} // namespace

FileDialog civ3::file_dialog::construct(rc::Cpu& c, FileDialog self) {
	self.vtable() = globals::file_dialog_vtable;
	self.filter_end().set(self.filter().addr);
	rc::wr8(c.mem, self.filter().addr + 1, 0);
	rc::wr8(c.mem, self.filter().addr, 0);
	rc::wr8(c.mem, self.file().addr, 0);
	rc::wr8(c.mem, self.title().addr, 0);
	rc::wr8(c.mem, self.unknown_20c().addr, 0);
	rc::wr8(c.mem, self.extension().addr, 0);
	rc::wr8(c.mem, self.folder().addr, 0);
	return self;
}

void civ3::file_dialog::destruct(rc::Cpu&, FileDialog self) { self.vtable() = globals::file_dialog_vtable; }

FileDialog civ3::file_dialog::destroy(rc::Cpu& c, FileDialog self, uint32_t flags) {
	destruct(c, self);
	if (flags & 1) direct<crt::operator_delete>(c, gaddr<void>(self.addr));
	return self;
}

int32_t civ3::file_dialog::add_filter(rc::Cpu& c, FileDialog self, gaddr<const char> patterns,
                                      gaddr<const char> description) {
	if (!description.addr || !patterns.addr) return 3;
	const int32_t room = 0x104 - static_cast<int32_t>(length(c, description.addr)) -
	                     static_cast<int32_t>(length(c, patterns.addr));
	if (room < static_cast<int32_t>(self.filter_end().get() - self.filter().addr)) return 4;
	// Each string goes after the last, the end moved past its NUL and an
	// empty string left there. The end is read anew after each copy, as a
	// pair that fills the filter writes over it.
	const auto add = [&](uint32_t s) {
		append(c, self.filter_end().get(), s);
		const uint32_t end = self.filter_end().get();
		self.filter_end().set(end + length(c, end) + 1);
		rc::wr8(c.mem, self.filter_end().get(), 0);
	};
	add(description.addr);
	add(patterns.addr);
	return 0;
}

int32_t civ3::file_dialog::set_extension(rc::Cpu& c, FileDialog self, gaddr<const char> extension) {
	return set(c, self.extension().addr, extension, 3);
}

int32_t civ3::file_dialog::set_title(rc::Cpu& c, FileDialog self, gaddr<const char> title) {
	return set(c, self.title().addr, title, 0x104);
}

CIV3_ADAPTER(file_dialog_construct, civ3::file_dialog::construct);
CIV3_ADAPTER(file_dialog_destruct, civ3::file_dialog::destruct);
CIV3_ADAPTER(file_dialog_delete, civ3::file_dialog::destroy);
CIV3_ADAPTER(file_dialog_add_filter, civ3::file_dialog::add_filter);
CIV3_ADAPTER(file_dialog_set_extension, civ3::file_dialog::set_extension);
CIV3_ADAPTER(file_dialog_set_title, civ3::file_dialog::set_title);
CIV3_ADAPTER(file_dialog_save, civ3::file_dialog::save);
CIV3_ADAPTER(file_dialog_open, civ3::file_dialog::open);
