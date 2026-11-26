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
#include "civ3/guest/bytes.h"
#include "platform/dialog.h"

#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace {

namespace dialog = platform::dialog;
using civ3::Bytes;
using civ3::FileDialog;
using civ3::gaddr;

// strcpy's: the bytes and the NUL.
void put(Bytes to, std::string_view text) {
	to.copy(text.data(), text.size());
	to.at<uint8_t>(text.size()) = 0;
}

// The filter's pairs, up to the empty string after them.
std::vector<dialog::Filter> filters(const rc::Cpu&, const FileDialog& d) {
	std::vector<dialog::Filter> out;
	// The last pair may leave its NUL in the filter_end slot.
	const Bytes filter = civ3::bytes_of(d.filter());
	const uint32_t limit = d.extension().ptr() - filter.ptr();
	uint32_t at = 0;
	const auto next = [&]() {
		std::string text;
		while (at < limit) {
			const uint8_t ch = filter.at<uint8_t>(at);
			if (!ch) break;
			text += static_cast<char>(ch);
			++at;
		}
		++at;
		return text;
	};
	while (at < limit) {
		std::string description = next();
		if (description.empty()) break;
		out.push_back({description, next()});
	}
	return out;
}

gaddr<char> choose(rc::Cpu& c, FileDialog d, dialog::Kind kind, bool name) {
	// A name to start at is the file's too.
	if (!d.title().get().empty()) put(civ3::bytes_of(d.file()), d.title().get());
	const std::optional<std::string> chosen =
		dialog::choose(c, {kind, filters(c, d), std::string(d.file().get()), std::string(d.folder().get()),
		                   std::string(d.extension().get())});
	if (!chosen) return gaddr<char>(nullptr);
	put(civ3::bytes_of(d.file()), *chosen);
	const size_t slash = chosen->rfind('\\');
	put(civ3::bytes_of(d.title()), slash == std::string::npos ? *chosen : chosen->substr(slash + 1));
	return gaddr<char>(name ? d.title().ptr() : d.file().ptr());
}

} // namespace

gaddr<char> civ3::file_dialog::save(rc::Cpu& c, FileDialog dialog, bool name, uint32_t) {
	return choose(c, dialog, dialog::Kind::save, name);
}

gaddr<char> civ3::file_dialog::open(rc::Cpu& c, FileDialog dialog, bool name, uint32_t) {
	return choose(c, dialog, dialog::Kind::open, name);
}

namespace {

// strcat as the compiler inlines it, copying forwards through any alias.
void append(rc::Cpu& c, Bytes to, Bytes text) {
	(to + to.str().size()).copy_forward(c, text, static_cast<uint32_t>(text.str().size()) + 1);
}

int32_t set(rc::Cpu& c, Bytes field, gaddr<const char> input, uint32_t max) {
	const Bytes text(c, input);
	if (text && text.str().size() > max) return 3;
	field.at<uint8_t>(0) = 0;
	if (text) append(c, field, text);
	return 0;
}

} // namespace

FileDialog civ3::file_dialog::construct(rc::Cpu&, FileDialog self) {
	self.vtable() = CIV3_VTABLE(file_dialog_vtable);
	self.filter_end().set(self.filter().ptr());
	self.filter().bytes()[1].set(0);
	self.filter().bytes()[0].set(0);
	self.file().bytes()[0].set(0);
	self.title().bytes()[0].set(0);
	self.unknown_20c()[0].set(0);
	self.extension().bytes()[0].set(0);
	self.folder().bytes()[0].set(0);
	return self;
}

void civ3::file_dialog::destruct(rc::Cpu&, FileDialog self) { self.vtable() = CIV3_VTABLE(file_dialog_vtable); }

FileDialog civ3::file_dialog::destroy(rc::Cpu& c, FileDialog self, uint32_t flags) {
	destruct(c, self);
	if (flags & 1) direct<crt::operator_delete>(c, self.ptr());
	return self;
}

int32_t civ3::file_dialog::add_filter(rc::Cpu& c, FileDialog self, gaddr<const char> patterns,
                                      gaddr<const char> description) {
	if (!description || !patterns) return 3;
	const int32_t room = 0x104 - static_cast<int32_t>(Bytes(c, description).str().size()) -
	                     static_cast<int32_t>(Bytes(c, patterns).str().size());
	if (room < static_cast<int32_t>(self.filter_end().get() - self.filter().ptr())) return 4;
	// Each string goes after the last, the end moved past its NUL and an
	// empty string left there. The end is read anew after each copy, as a
	// pair that fills the filter writes over it.
	const auto add = [&](gaddr<const char> text) {
		append(c, Bytes(self.filter_end()), Bytes(c, text));
		const Bytes end(self.filter_end());
		self.filter_end().set((end + static_cast<uint32_t>(end.str().size()) + 1).ptr<char>());
		Bytes(self.filter_end()).at<uint8_t>(0) = 0;
	};
	add(description);
	add(patterns);
	return 0;
}

int32_t civ3::file_dialog::set_extension(rc::Cpu& c, FileDialog self, gaddr<const char> extension) {
	return set(c, civ3::bytes_of(self.extension()), extension, 3);
}

int32_t civ3::file_dialog::set_title(rc::Cpu& c, FileDialog self, gaddr<const char> title) {
	return set(c, civ3::bytes_of(self.title()), title, 0x104);
}

CIV3_ADAPTER(file_dialog_construct, civ3::file_dialog::construct);
CIV3_ADAPTER(file_dialog_destruct, civ3::file_dialog::destruct);
CIV3_ADAPTER(file_dialog_delete, civ3::file_dialog::destroy);
CIV3_ADAPTER(file_dialog_add_filter, civ3::file_dialog::add_filter);
CIV3_ADAPTER(file_dialog_set_extension, civ3::file_dialog::set_extension);
CIV3_ADAPTER(file_dialog_set_title, civ3::file_dialog::set_title);
CIV3_ADAPTER(file_dialog_save, civ3::file_dialog::save);
CIV3_ADAPTER(file_dialog_open, civ3::file_dialog::open);
