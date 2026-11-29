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
#include "civ3/raw.h"
#include "civ3/text.h"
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

// The filter's pairs, up to the empty string after them.
std::vector<dialog::Filter> filters(const FileDialog& d) {
	std::vector<dialog::Filter> out;
	// The last pair may leave its NUL in the filter_end slot.
	const uint8_t* const filter = civ3::raw_bytes(d.filter().ptr());
	const auto limit = static_cast<uint32_t>(d.extension().ptr() - d.filter().ptr());
	uint32_t at = 0;
	const auto next = [&]() {
		std::string text;
		while (at < limit) {
			const uint8_t ch = filter[at];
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

gaddr<char> choose(FileDialog d, dialog::Kind kind, bool name) {
	// A name to start at is the file's too.
	if (!d.title().empty()) {
		const std::string_view title = d.title().view();
		// A title of all 0x104 bytes (set_title allows one) fills `file`, and
		// strcpy's NUL lands on the title's first byte.
		if (title.size() == d.file().capacity) {
			d.file().assign_n(title, title.size());
			d.title()[0] = 0;
		} else {
			d.file().assign(title);
		}
	}
	const std::optional<std::string> chosen =
		dialog::choose({kind, filters(d), std::string(d.file().view()), std::string(d.folder().view()),
		                   std::string(d.extension().view())});
	if (!chosen) return gaddr<char>(nullptr);
	// At most MAX_PATH bytes with the NUL, as the header says, so both fit.
	d.file().assign(*chosen);
	const size_t slash = chosen->rfind('\\');
	d.title().assign(slash == std::string::npos ? *chosen : chosen->substr(slash + 1));
	return gaddr<char>(name ? d.title().ptr() : d.file().ptr());
}

} // namespace

gaddr<char> civ3::file_dialog::save(FileDialog dialog, bool name, uint32_t) {
	return choose(dialog, dialog::Kind::save, name);
}

gaddr<char> civ3::file_dialog::open(FileDialog dialog, bool name, uint32_t) {
	return choose(dialog, dialog::Kind::open, name);
}

namespace {

// strcat as the compiler inlines it, copying forwards through any alias.
void append(char* to, const char* text) {
	civ3::copy_forward(reinterpret_cast<uint8_t*>(to + std::strlen(to)), reinterpret_cast<const uint8_t*>(text),
	                   static_cast<uint32_t>(std::strlen(text)) + 1);
}

// The text, of at most `max` characters, strcat onto the emptied field.
template <size_t N> int32_t set(civ3::FixedString<N>& field, gaddr<const char> input, uint32_t max) {
	const char* const text = civ3::chars(input);
	if (text && std::strlen(text) > max) return 3;
	field[0] = 0;
	if (text) field.append(text);
	return 0;
}

} // namespace

FileDialog civ3::file_dialog::construct(FileDialog self) {
	self.vtable() = CIV3_VTABLE(file_dialog_vtable);
	self.filter_end().set(self.filter().ptr());
	self.filter()[1] = 0;
	self.filter()[0] = 0;
	self.file()[0] = 0;
	self.title()[0] = 0;
	self.unknown_20c()[0].set(0);
	self.extension()[0] = 0;
	self.folder()[0] = 0;
	return self;
}

void civ3::file_dialog::destruct(FileDialog self) { self.vtable() = CIV3_VTABLE(file_dialog_vtable); }

FileDialog civ3::file_dialog::destroy(FileDialog self, uint32_t flags) {
	destruct(self);
	if (flags & 1) crt::operator_delete(self.ptr());
	return self;
}

int32_t civ3::file_dialog::add_filter(FileDialog self, gaddr<const char> patterns, gaddr<const char> description) {
	if (!description || !patterns) return 3;
	const int32_t room = 0x104 - static_cast<int32_t>(std::strlen(civ3::chars(description))) -
	                     static_cast<int32_t>(std::strlen(civ3::chars(patterns)));
	if (room < static_cast<int32_t>(self.filter_end().get() - self.filter().ptr())) return 4;
	// Each string goes after the last, the end moved past its NUL and an
	// empty string left there. The end is read anew after each copy, as a
	// pair that fills the filter writes over it.
	const auto add = [&](gaddr<const char> text) {
		append(civ3::chars(self.filter_end().get()), civ3::chars(text));
		const gaddr<char> end = self.filter_end();
		self.filter_end().set(end + static_cast<int32_t>(std::strlen(civ3::chars(end))) + 1);
		civ3::chars(self.filter_end().get())[0] = 0;
	};
	add(description);
	add(patterns);
	return 0;
}

int32_t civ3::file_dialog::set_extension(FileDialog self, gaddr<const char> extension) {
	return set(self.extension(), extension, 3);
}

// A title of all 0x104 bytes passes the check, and its NUL goes on past the
// field into unknown_20c's first byte, as the original's strcat puts it.
int32_t civ3::file_dialog::set_title(FileDialog self, gaddr<const char> title) {
	if (title && std::strlen(chars(title)) == self.title().capacity) {
		self.title().assign_n(chars(title), self.title().capacity);
		self.unknown_20c()[0] = 0;
		return 0;
	}
	return set(self.title(), title, 0x104);
}

