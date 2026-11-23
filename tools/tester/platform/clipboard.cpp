#include "civ3/guest/override.h"
#include "platform/clipboard.h"

namespace platform::clipboard {
bool set(rc::Cpu& c, std::string_view text) {
	using namespace civ3;
	if (!platform_import(c, imports::OpenClipboard, {0})) return false;
	platform_import(c, imports::EmptyClipboard);
	const auto size = static_cast<uint32_t>(text.size() + 1);
	const uint32_t block = platform_import(c, imports::GlobalAlloc, {0x2000, size});
	const uint32_t dest = block ? platform_import(c, imports::GlobalLock, {block}) : 0;
	bool copied = false;
	if (dest) {
		std::strncpy(reinterpret_cast<char*>(c.mem + dest), text.data(), size - 1);
		rc::wr8(c.mem, dest + size - 1, 0);
		platform_import(c, imports::GlobalUnlock, {block});
		copied = platform_import(c, imports::SetClipboardData, {1, block}) != 0;
	}
	platform_import(c, imports::CloseClipboard);
	return copied;
}

bool read(rc::Cpu& c, const std::function<void(std::string_view)>& receive) {
	using namespace civ3;
	if (!platform_import(c, imports::OpenClipboard, {0})) return false;
	const uint32_t block = platform_import(c, imports::GetClipboardData, {1});
	const uint32_t src = block ? platform_import(c, imports::GlobalLock, {block}) : 0;
	if (src) {
		receive(reinterpret_cast<const char*>(c.mem + src));
		platform_import(c, imports::GlobalUnlock, {block});
	}
	platform_import(c, imports::CloseClipboard);
	return true;
}
}
