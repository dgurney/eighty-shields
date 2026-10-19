// A saved game's file header (docs/re/saves.md). The loader maps the
// decompressed file into guest memory and reads the header there, field by
// field into globals; the writer writes it at the start of the mapped file.
#pragma once

#include "civ3/view.h"

namespace civ3 {

// The header as the game writes it, from format 0x11.7 on: earlier formats
// lack the minor version (before major 0x11) and the GUID (before minor 7),
// and the fields after them move up. The records follow.
#pragma pack(push, 1)
struct SaveHeaderLayout {
	char magic[5];                     // 0x00, "CIV3" and its NUL
	uint8_t end_of_text;               // 0x05, 0x1a (^Z)
	int32_t major;                     // 0x06
	int32_t minor;                     // 0x0a
	uint8_t guid[16];                  // 0x0e, the game's
};
#pragma pack(pop)
static_assert(offsetof(SaveHeaderLayout, end_of_text) == 0x05);
static_assert(offsetof(SaveHeaderLayout, major) == 0x06);
static_assert(offsetof(SaveHeaderLayout, minor) == 0x0a);
static_assert(offsetof(SaveHeaderLayout, guid) == 0x0e);
static_assert(sizeof(SaveHeaderLayout) == 0x1e);

struct SaveHeader : View<SaveHeader, SaveHeaderLayout> {
	using View::View;
	CIV3_FIELD(magic) CIV3_FIELD(end_of_text) CIV3_FIELD(major) CIV3_FIELD(minor) CIV3_FIELD(guid)

	// The format the game writes. The loader refuses majors below 0x0e and the
	// minor 1.
	static constexpr int32_t current_major = 0x18;
	static constexpr int32_t current_minor = 0x0a;
	static constexpr int32_t oldest_major = 0x0e;
	// The first formats with a minor version, and with a GUID.
	static constexpr int32_t first_major_with_minor = 0x11;
	static constexpr int32_t first_minor_with_guid = 7;
	static constexpr uint8_t end_of_text_mark = 0x1a;
};

// Where the loader keeps the header's fields: the format of the saved game
// last loaded (the writer sets the current one), and the game's GUID.
inline Field<int32_t> save_major(const rc::Cpu& c) { return {c.mem, globals::save_major}; }
inline Field<int32_t> save_minor(const rc::Cpu& c) { return {c.mem, globals::save_minor}; }
inline Array<Field<uint8_t>, 16> save_guid(const rc::Cpu& c) { return {c.mem, globals::save_guid}; }

} // namespace civ3
