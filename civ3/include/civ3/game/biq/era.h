// The scenario's ERAS records: the four eras, with the names their
// researchers take.
#pragma once

#include "civ3/crt/runtime.h"
#include "civ3/guest/native.h"
#include "civ3/guest/view.h"

namespace civ3::biq {

struct EraLayout {
	uint32_t unread;                   // 0x000, of the record's length, the bytes not read
	char name[64];                     // 0x004
	char civilopedia_entry[32];        // 0x044
	char researcher_names[5][32];      // 0x064
	int32_t researcher_name_count;     // 0x104, of researcher_names, those used
	int32_t unknown_108;               // 0x108, 1 from the constructor, and in conquests.biq
};
static_assert(offsetof(EraLayout, name) == 0x004);
static_assert(offsetof(EraLayout, civilopedia_entry) == 0x044);
static_assert(offsetof(EraLayout, researcher_names) == 0x064);
static_assert(offsetof(EraLayout, researcher_name_count) == 0x104);
static_assert(offsetof(EraLayout, unknown_108) == 0x108);
static_assert(sizeof(EraLayout) == 0x10c);

struct Era : View<Era, EraLayout> {
	using View::View;
	static constexpr uint32_t tag = fourcc("ERAS");
	CIV3_FIELDS(unread, name, civilopedia_entry, researcher_names, researcher_name_count, unknown_108)
};

namespace era {

gaddr<char> clear_researchers(rc::Cpu& c, Era r);
int32_t read(rc::Cpu& c, Era r, gaddr<CrtFile> file);

// write(file): the record's length and fields (writer.h), as its reader
// reads them. Returns fseek's result.
int32_t write(rc::Cpu& c, Era r, gaddr<CrtFile> file);

} // namespace era

} // namespace civ3::biq

CIV3_NATIVE(thiscall, civ3::biq::era::write, biq_era_write);
CIV3_NATIVE(thiscall, civ3::biq::era::clear_researchers, biq_era_clear_researchers);
CIV3_NATIVE(thiscall, civ3::biq::era::read, biq_era_read);
