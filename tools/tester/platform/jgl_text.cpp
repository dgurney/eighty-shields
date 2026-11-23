// The platform's text (platform/text.h) in the tester, for jgl.dll's font
// object: each call makes the calls of jgl's import stubs that the original
// makes where it stands, in the same order and with the same arguments (a
// structure of its frame as one on the stack, which the call log takes for a
// constant), so that the hand-written function and its original get the same
// answers and leave the same call log. The last error is the stubs' own,
// which GetLastError, not logged, gives.
#include "civ3/guest/jgl_override.h"
#include "platform/text.h"

namespace platform::text {

namespace {

uint32_t imp(rc::Cpu& c, uint32_t slot, std::initializer_list<uint32_t> args = {}) {
	return civ3::call_import(c, slot, args);
}

class Local {
public:
	Local(rc::Cpu& c, uint32_t size) : c_(c), esp_(c.esp) {
		c.esp -= (size + 3) & ~3u;
		at = c.esp;
	}
	~Local() { c_.esp = esp_; }
	Local(const Local&) = delete;
	Local& operator=(const Local&) = delete;
	uint32_t at;

private:
	rc::Cpu& c_;
	uint32_t esp_;
};

uint32_t get(const rc::Cpu& c, uint32_t at) { return rc::rd32(c.mem, at); }

// GetStockObject's SYSTEM_FONT, which the measuring context is given back;
// ERROR_FILE_EXISTS, which a resource file already there leaves; and
// HWND_BROADCAST and WM_FONTCHANGE.
constexpr uint32_t system_font = 13, file_exists = 0x50, broadcast = 0xffff, font_change = 0x1d;

} // namespace

// The font slot 0x04's (0x1003c3e0).
Install install(rc::Cpu& c, uint32_t resource, uint32_t file) {
	if (!imp(c, jgl::imports::CreateScalableFontResourceA, {0, resource, file, 0})) {
		const uint32_t error = imp(c, jgl::imports::GetLastError);
		if (error != file_exists && error != 0) return Install::unwritable;
	}
	if (!imp(c, jgl::imports::AddFontResourceA, {resource})) {
		imp(c, jgl::imports::GetLastError);
		return Install::unreadable;
	}
	changed(c);
	return Install::ok;
}

void uninstall(rc::Cpu& c, uint32_t resource) { imp(c, jgl::imports::RemoveFontResourceA, {resource}); }

void changed(rc::Cpu& c) { imp(c, jgl::imports::PostMessageA, {broadcast, font_change, 0, 0}); }

// The font slot 0x08's (0x1003c270): a LOGFONTA of the frame, the face
// copied whole as strcpy copies it.
uint32_t create(rc::Cpu& c, const Spec& spec) {
	const Local lf(c, 0x1c + static_cast<uint32_t>(spec.face.size()) + 1);
	const uint32_t dwords[] = {static_cast<uint32_t>(spec.height), static_cast<uint32_t>(spec.width),
	                           static_cast<uint32_t>(spec.escapement), static_cast<uint32_t>(spec.orientation),
	                           static_cast<uint32_t>(spec.weight)};
	for (uint32_t k = 0; k < 5; ++k) rc::wr32(c.mem, lf.at + 4 * k, dwords[k]);
	const uint8_t bytes[] = {spec.italic, spec.underline, spec.strikeout, spec.charset, spec.out_precision,
	                         spec.clip_precision, spec.quality, spec.pitch_family};
	for (uint32_t k = 0; k < 8; ++k) rc::wr8(c.mem, lf.at + 0x14 + k, bytes[k]);
	for (uint32_t k = 0; k <= spec.face.size(); ++k)
		rc::wr8(c.mem, lf.at + 0x1c + k, k < spec.face.size() ? static_cast<uint8_t>(spec.face[k]) : 0);
	return imp(c, jgl::imports::CreateFontIndirectA, {lf.at});
}

bool destroy(rc::Cpu& c, uint32_t font) { return imp(c, jgl::imports::DeleteObject, {font}) != 0; }

uint32_t open_context(rc::Cpu& c) { return imp(c, jgl::imports::CreateCompatibleDC, {0}); }
bool close_context(rc::Cpu& c, uint32_t context) { return imp(c, jgl::imports::DeleteDC, {context}) != 0; }

// The font slot 0x08's: the font selected into the context, a TEXTMETRICA of
// the frame, the system font selected back.
std::optional<Metrics> metrics(rc::Cpu& c, uint32_t context, uint32_t font) {
	imp(c, jgl::imports::SelectObject, {context, font});
	const Local tm(c, 0x38);
	const uint32_t measured = imp(c, jgl::imports::GetTextMetricsA, {context, tm.at});
	imp(c, jgl::imports::SelectObject, {context, imp(c, jgl::imports::GetStockObject, {system_font})});
	if (!measured) return std::nullopt;
	Metrics m;
	m.height = static_cast<int32_t>(get(c, tm.at));
	m.ascent = static_cast<int32_t>(get(c, tm.at + 4));
	m.descent = static_cast<int32_t>(get(c, tm.at + 8));
	m.internal_leading = static_cast<int32_t>(get(c, tm.at + 12));
	m.external_leading = static_cast<int32_t>(get(c, tm.at + 16));
	m.average_width = static_cast<int32_t>(get(c, tm.at + 20));
	m.maximum_width = static_cast<int32_t>(get(c, tm.at + 24));
	m.weight = static_cast<int32_t>(get(c, tm.at + 28));
	m.italic = rc::rd8(c.mem, tm.at + 48) != 0;
	m.underline = rc::rd8(c.mem, tm.at + 49) != 0;
	m.strikeout = rc::rd8(c.mem, tm.at + 50) != 0;
	return m;
}

// The font slot 0x10's (0x1003c600): a SIZE of the frame.
std::optional<Extent> extent(rc::Cpu& c, uint32_t context, uint32_t font, uint32_t text, uint32_t length) {
	imp(c, jgl::imports::SelectObject, {context, font});
	const Local size(c, 8);
	const uint32_t measured = imp(c, jgl::imports::GetTextExtentPoint32A, {context, text, length, size.at});
	imp(c, jgl::imports::SelectObject, {context, imp(c, jgl::imports::GetStockObject, {system_font})});
	if (!measured) return std::nullopt;
	return Extent{static_cast<int32_t>(get(c, size.at)), static_cast<int32_t>(get(c, size.at + 4))};
}

} // namespace platform::text
