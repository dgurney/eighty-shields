// The engine's INI file (civ3/include/civ3/engine/ini_file.h).
//
// The original copies the process's current directory with
// GetCurrentDirectoryA the first time a file without a folder of its own is
// read. That is always the game's folder: the game relies on it, the
// original file browser, the only code that changed it, set it back before
// anything read a file again, and the hand-written one never changes it. So
// the copy is of the platform's name for the game's folder, made on the heap
// as the original's, which the file owns.

#include "civ3/engine/ini_file.h"

#include "civ3/crt/runtime.h"
#include "civ3/override.h"
#include "platform/vfs.h"

CIV3_HAND_WRITTEN(text_reader_close);
CIV3_HAND_WRITTEN(text_reader_base_destruct);

#include <cstring>
#include <string>
#include <string_view>

namespace {

// strcpy's: the bytes and the NUL.
void put(rc::Cpu& c, uint32_t to, std::string_view s) {
	std::memcpy(civ3::ptr(c, to), s.data(), s.size());
	rc::wr8(c.mem, to + static_cast<uint32_t>(s.size()), 0);
	RC_AUDIT_WRITE(to, static_cast<uint32_t>(s.size() + 1));
}

// A copy of the string at `from` on the heap (operator new's), as the
// original's strlen, new and copy loop make it.
uint32_t copy_string(rc::Cpu& c, uint32_t from) {
	const std::string_view text = civ3::ptr(c, from);
	const uint32_t to = civ3::direct<civ3::crt::operator_new>(c, static_cast<uint32_t>(text.size() + 1)).addr;
	put(c, to, text);
	return to;
}

} // namespace

void civ3::ini_file::set_path(rc::Cpu& c, IniFile file, gaddr<char> path) {
	if (!path.addr) return;
	if (file.name().get()) civ3::direct<crt::operator_delete>(c, gaddr<void>(file.name().get()));
	char* const slash = std::strrchr(civ3::ptr(c, path.addr), '\\');
	if (!slash) {
		file.name().set(copy_string(c, path.addr));
		return;
	}
	const uint32_t at = path.addr + static_cast<uint32_t>(slash - civ3::ptr(c, path.addr));
	rc::wr8(c.mem, at, 0);
	if (file.folder().get()) civ3::direct<crt::operator_delete>(c, gaddr<void>(file.folder().get()));
	file.folder().set(copy_string(c, path.addr));
	rc::wr8(c.mem, at, '\\');
	file.name().set(copy_string(c, at + 1));
}

bool civ3::ini_file::path(rc::Cpu& c, IniFile file) {
	if (!file.folder().get()) {
		constexpr std::string_view folder = platform::vfs::kGameFolder;
		const gaddr<void> copy = civ3::direct<crt::operator_new>(c, static_cast<uint32_t>(folder.size() + 1));
		file.folder().set(copy.addr);
		put(c, copy.addr, folder);
	}
	if (!file.folder().get() || !file.name().get() || !rc::rd8(c.mem, file.section().addr)) return false;
	const std::string folder = civ3::ptr(c, file.folder().get());
	const std::string name = civ3::ptr(c, file.name().get());
	put(c, file.path().addr, folder);
	if (folder.size() + name.size() + 1 > sizeof(IniFileLayout::path)) return false;
	put(c, file.path().addr, folder + "\\" + name);
	return true;
}

void civ3::ini_file::destruct(rc::Cpu& c, IniFile file) {
	constexpr uint32_t reader_at = 0x24c;
	rc::wr32(c.mem, file.addr, globals::ini_file_vtable);
	for (const uint32_t block : {file.folder().get(), file.name().get()})
		if (block) direct<crt::operator_delete>(c, gaddr<void>(block));
	call_method(c, civ3_text_reader_close, file.addr + reader_at);
	rc::wr32(c.mem, file.addr + reader_at, globals::text_reader_vtable);
	call_method(c, civ3_text_reader_base_destruct, file.addr + reader_at);
}

civ3::IniFile civ3::ini_file::scalar_deleting_destructor(rc::Cpu& c, IniFile file, uint32_t flags) {
	direct<destruct>(c, file);
	if (flags & 1) direct<crt::operator_delete>(c, gaddr<void>(file.addr));
	return file;
}

CIV3_ADAPTER(ini_file_path, civ3::ini_file::path);
CIV3_ADAPTER(ini_file_destruct, civ3::ini_file::destruct);
CIV3_ADAPTER(ini_file_delete, civ3::ini_file::scalar_deleting_destructor);
CIV3_ADAPTER(ini_file_set_path, civ3::ini_file::set_path);
